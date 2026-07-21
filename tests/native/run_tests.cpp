#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "zigbee_mirror/bridge_logic.h"
#include "zigbee_mirror/config.h"
#include "zigbee_mirror/ha_rest_api.h"
#include "zigbee_mirror/ha_ws_messages.h"
#include "zigbee_mirror/json.h"
#include "zigbee_mirror/mapping.h"
#include "zigbee_mirror/mqtt_telemetry.h"
#include "zigbee_mirror/ota_protocol.h"
#include "zigbee_mirror/update_manifest.h"
#include "zigbee_mirror/uart_frame.h"
#include "zigbee_mirror/zigbee_endpoint_plan.h"

namespace {

int failures = 0;

void expect(bool condition, const std::string &message)
{
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void test_mapping_validation()
{
    using namespace zigbee_mirror;

    Mapping ok{1, EntityDomain::Switch, SensorKind::Generic, "Kitchen", "switch.kitchen"};
    expect(validate_mapping(ok).empty(), "valid switch mapping is accepted");

    Mapping bad_domain{1, EntityDomain::Switch, SensorKind::Generic, "Kitchen", "light.kitchen"};
    expect(!validate_mapping(bad_domain).empty(), "entity domain mismatch is rejected");

    std::vector<Mapping> duplicate = {
        {1, EntityDomain::Switch, SensorKind::Generic, "A", "switch.a"},
        {1, EntityDomain::Switch, SensorKind::Generic, "B", "switch.b"},
    };
    expect(validate_mappings(duplicate) == "duplicate endpoint_id", "duplicate endpoints are rejected");
}

void test_uart_frame_round_trip()
{
    using namespace zigbee_mirror;

    const Frame input{
        FrameType::SetOnOff,
        42,
        make_onoff_payload(3, true),
    };

    const std::vector<uint8_t> bytes = encode_frame(input);
    expect(bytes.size() == 11, "on/off frame has expected size");
    expect(bytes[0] == kFrameSof, "frame starts with SOF");

    FrameDecoder decoder;
    Frame output;
    DecodeStatus status = DecodeStatus::NeedMore;
    for (const uint8_t byte : bytes) {
        status = decoder.push(byte, &output);
    }

    expect(status == DecodeStatus::FrameReady, "decoder returns ready after complete frame");
    expect(output.type == input.type, "decoded frame type matches");
    expect(output.sequence == input.sequence, "decoded sequence matches");

    OnOffPayload payload;
    expect(parse_onoff_payload(output.payload, &payload), "decoded payload parses");
    expect(payload.endpoint_id == 3, "decoded endpoint matches");
    expect(payload.on, "decoded on/off state matches");

    const Frame applied{
        FrameType::StateApplied,
        43,
        make_onoff_payload(3, false),
    };
    const std::vector<uint8_t> applied_bytes = encode_frame(applied);
    Frame applied_output;
    status = DecodeStatus::NeedMore;
    for (const uint8_t byte : applied_bytes) {
        status = decoder.push(byte, &applied_output);
    }
    expect(status == DecodeStatus::FrameReady, "state applied frame decodes");
    expect(applied_output.type == FrameType::StateApplied, "state applied frame type is preserved");
    expect(applied_output.sequence == 43, "state applied sequence is preserved");
    expect(parse_onoff_payload(applied_output.payload, &payload), "state applied payload parses");
    expect(payload.endpoint_id == 3 && !payload.on, "state applied value matches");
}

void test_endpoint_config_payload()
{
    using namespace zigbee_mirror;

    const std::vector<Mapping> mappings = {
        {1, EntityDomain::Switch, SensorKind::Generic, "Switch", "switch.shelly"},
        {2, EntityDomain::Sensor, SensorKind::Temperature, "Temp", "sensor.room_temperature"},
    };

    const std::vector<uint8_t> payload = make_endpoint_config_payload(mappings);
    EndpointConfigPayload parsed;
    std::string error;
    expect(parse_endpoint_config_payload(payload, &parsed, &error), "endpoint config payload parses");
    expect(parsed.mappings.size() == 2, "endpoint config mapping count");
    expect(parsed.mappings[0].entity_id == "switch.shelly", "first endpoint entity");
    expect(parsed.mappings[1].sensor_kind == SensorKind::Temperature, "second endpoint sensor kind");

    std::vector<uint8_t> truncated = payload;
    truncated.pop_back();
    expect(!parse_endpoint_config_payload(truncated, &parsed, &error), "truncated endpoint config is rejected");

    StatusPayload status;
    expect(parse_status_payload(make_status_payload(StatusCode::EndpointConfigApplied, "applied"),
                                &status),
           "endpoint config status payload parses");
    expect(status.code == StatusCode::EndpointConfigApplied, "endpoint config status code round trips");
    expect(status.message == "applied", "endpoint config status message round trips");
}

void test_uart_crc_error()
{
    using namespace zigbee_mirror;

    std::vector<uint8_t> bytes = encode_frame({FrameType::Status, 1, make_status_payload(StatusCode::Booted, "ok")});
    bytes[4] ^= 0x11;

    FrameDecoder decoder;
    Frame output;
    DecodeStatus status = DecodeStatus::NeedMore;
    for (const uint8_t byte : bytes) {
        status = decoder.push(byte, &output);
    }

    expect(status == DecodeStatus::CrcError, "corrupted frame returns CRC error");
}

void test_ota_protocol_payloads()
{
    using namespace zigbee_mirror::ota_protocol;

    std::array<uint8_t, kSha256Size> sha = {};
    sha[0] = 0xa5;
    sha[31] = 0x5a;

    const std::vector<uint8_t> begin = make_begin_payload(123456, sha.data());
    BeginPayload parsed_begin;
    expect(parse_begin_payload(begin, &parsed_begin), "OTA begin payload parses");
    expect(parsed_begin.image_size == 123456, "OTA begin size round trips");
    expect(parsed_begin.sha256[0] == 0xa5 && parsed_begin.sha256[31] == 0x5a, "OTA begin SHA round trips");

    const uint8_t data[] = {1, 2, 3, 4};
    const std::vector<uint8_t> chunk = make_chunk_payload(4096, data, sizeof(data));
    ChunkPayload parsed_chunk;
    expect(parse_chunk_payload(chunk, &parsed_chunk), "OTA chunk payload parses");
    expect(parsed_chunk.offset == 4096, "OTA chunk offset round trips");
    expect(parsed_chunk.size == sizeof(data), "OTA chunk size round trips");
    expect(parsed_chunk.data != nullptr && parsed_chunk.data[2] == 3, "OTA chunk data points to payload bytes");

    const std::vector<uint8_t> end = make_end_payload(123456, sha.data());
    EndPayload parsed_end;
    expect(parse_end_payload(end, &parsed_end), "OTA end payload parses");
    expect(parsed_end.image_size == 123456, "OTA end size round trips");
    expect(!is_zero_sha256(parsed_end.sha256.data()), "OTA end SHA is not zero");

    const std::vector<uint8_t> ack = make_ack_payload(kCommandChunk, kResultOk, 4100, "written");
    AckPayload parsed_ack;
    expect(parse_ack_payload(ack, &parsed_ack), "OTA ack payload parses");
    expect(parsed_ack.command == kCommandChunk, "OTA ack command round trips");
    expect(parsed_ack.result == kResultOk, "OTA ack result round trips");
    expect(parsed_ack.offset == 4100, "OTA ack offset round trips");
    expect(parsed_ack.message == "written", "OTA ack message round trips");

    std::vector<uint8_t> bad_chunk = chunk;
    bad_chunk[5] = 0xff;
    expect(!parse_chunk_payload(bad_chunk, &parsed_chunk), "OTA chunk rejects mismatched length");

    InfoPayload info;
    info.uptime_ms = 9876;
    info.ota_active = true;
    info.ota_written = 2048;
    info.ota_expected_size = 4096;
    info.firmware_name = "zigbee-mirror-h2";
    info.firmware_version = "0.1.0+test";
    info.build_timestamp = "2026-07-06T19:00:00+02:00";
    info.idf_version = "v5.5";
    info.endpoint_count = 3;
    info.endpoint_config_revision = 7;
    info.zigbee_role = "router";
    info.zigbee_routing_enabled = true;
    info.zigbee_started = true;
    info.zigbee_joined = true;
    info.zigbee_restart_required = false;
    info.zigbee_waiting_for_config = false;
    info.zigbee_endpoint_id = 11;
    info.zigbee_active_endpoints = {11, 12, 13};
    info.zigbee_commands_received = 42;
    info.zigbee_pairing_requested = true;
    info.zigbee_pairing_active = true;
    info.zigbee_pairing_window_s = 180;
    info.zigbee_pairing_remaining_s = 121;
    info.zigbee_factory_new = true;
    info.zigbee_pan_id = 0x1a2b;
    info.zigbee_channel = 15;
    info.zigbee_short_address = 0x3344;
    info.zigbee_last_signal = 0x55;
    info.zigbee_last_status = 0x103;
    info.zigbee_last_signal_name = "ESP_ZB_BDB_SIGNAL_STEERING";
    info.zigbee_last_status_name = "ESP_ERR_TIMEOUT";
    info.zigbee_last_event = "Zigbee network steering failed: ESP_ERR_TIMEOUT";

    const std::vector<uint8_t> info_payload = make_info_response_payload(info);
    InfoPayload parsed_info;
    expect(parse_info_response_payload(info_payload, &parsed_info), "OTA info payload parses");
    expect(parsed_info.uptime_ms == 9876, "OTA info uptime round trips");
    expect(parsed_info.ota_active, "OTA info active flag round trips");
    expect(parsed_info.ota_written == 2048, "OTA info written offset round trips");
    expect(parsed_info.firmware_name == "zigbee-mirror-h2", "OTA info firmware name round trips");
    expect(parsed_info.firmware_version == "0.1.0+test", "OTA info version round trips");
    expect(parsed_info.idf_version == "v5.5", "OTA info IDF version round trips");
    expect(parsed_info.endpoint_count == 3, "OTA info endpoint count round trips");
    expect(parsed_info.endpoint_config_revision == 7, "OTA info endpoint config revision round trips");
    expect(parsed_info.zigbee_role == "router", "OTA info Zigbee role round trips");
    expect(parsed_info.zigbee_routing_enabled, "OTA info Zigbee routing flag round trips");
    expect(parsed_info.zigbee_started, "OTA info Zigbee started flag round trips");
    expect(parsed_info.zigbee_joined, "OTA info Zigbee joined flag round trips");
    expect(!parsed_info.zigbee_restart_required, "OTA info Zigbee restart flag round trips");
    expect(!parsed_info.zigbee_waiting_for_config, "OTA info Zigbee waiting flag round trips");
    expect(parsed_info.zigbee_endpoint_id == 11, "OTA info Zigbee endpoint round trips");
    expect(parsed_info.zigbee_active_endpoints == std::vector<uint8_t>({11, 12, 13}),
           "OTA info Zigbee active endpoints round trip");
    expect(parsed_info.zigbee_commands_received == 42, "OTA info Zigbee command count round trips");
    expect(parsed_info.zigbee_pairing_requested, "OTA info Zigbee pairing request flag round trips");
    expect(parsed_info.zigbee_pairing_active, "OTA info Zigbee pairing active flag round trips");
    expect(parsed_info.zigbee_pairing_window_s == 180, "OTA info Zigbee pairing window round trips");
    expect(parsed_info.zigbee_pairing_remaining_s == 121, "OTA info Zigbee pairing remaining time round trips");
    expect(parsed_info.zigbee_factory_new, "OTA info Zigbee factory-new flag round trips");
    expect(parsed_info.zigbee_pan_id == 0x1a2b, "OTA info Zigbee PAN ID round trips");
    expect(parsed_info.zigbee_channel == 15, "OTA info Zigbee channel round trips");
    expect(parsed_info.zigbee_short_address == 0x3344, "OTA info Zigbee short address round trips");
    expect(parsed_info.zigbee_last_signal == 0x55, "OTA info Zigbee last signal code round trips");
    expect(parsed_info.zigbee_last_status == 0x103, "OTA info Zigbee last status code round trips");
    expect(parsed_info.zigbee_last_signal_name == "ESP_ZB_BDB_SIGNAL_STEERING",
           "OTA info Zigbee last signal name round trips");
    expect(parsed_info.zigbee_last_status_name == "ESP_ERR_TIMEOUT",
           "OTA info Zigbee last status name round trips");
    expect(parsed_info.zigbee_last_event == "Zigbee network steering failed: ESP_ERR_TIMEOUT",
           "OTA info Zigbee last event round trips");

    std::vector<uint8_t> legacy_info_payload = info_payload;
    legacy_info_payload.resize(legacy_info_payload.size() - 1 - info.zigbee_active_endpoints.size());
    InfoPayload parsed_legacy_info;
    expect(parse_info_response_payload(legacy_info_payload, &parsed_legacy_info),
           "OTA info payload without active endpoint suffix parses");
    expect(parsed_legacy_info.zigbee_active_endpoints.empty(),
           "OTA info legacy payload omits active endpoint list");

    const std::vector<uint8_t> pair_payload = make_zigbee_pair_payload();
    expect(pair_payload.size() == 3 && pair_payload[0] == kCommandZigbeePair, "Zigbee pair payload is encoded");
    expect(pair_payload[1] == 180 && pair_payload[2] == 0, "Zigbee pair default window is encoded");
    const std::vector<uint8_t> custom_pair_payload = make_zigbee_pair_payload(45);
    expect(custom_pair_payload.size() == 3 && custom_pair_payload[1] == 45 && custom_pair_payload[2] == 0,
           "Zigbee pair custom window is encoded");
    expect(std::string(command_name(kCommandZigbeePair)) == "zigbee_pair", "Zigbee pair command has a name");
}

void test_bridge_logic()
{
    using namespace zigbee_mirror;

    MirrorRegistry registry;
    std::string error;
    expect(registry.set_mappings({
               {1, EntityDomain::Switch, SensorKind::Generic, "Switch", "switch.shelly"},
               {2, EntityDomain::Light, SensorKind::Generic, "Light", "light.lamp"},
               {3, EntityDomain::Sensor, SensorKind::Temperature, "Temp", "sensor.room_temperature"},
               {4, EntityDomain::BinarySensor, SensorKind::Generic, "Door", "binary_sensor.door"},
           },
           &error),
           "registry accepts mixed mappings");

    HaServiceCall switch_call;
    expect(registry.command_to_ha({1, true, true, std::nullopt}, &switch_call, &error),
           "switch command maps to HA call");
    expect(switch_call.domain == "switch", "switch call domain");
    expect(switch_call.service == "turn_on", "switch call service");
    expect(switch_call.entity_id == "switch.shelly", "switch call entity");

    HaServiceCall light_call;
    expect(registry.command_to_ha({2, true, true, 128}, &light_call, &error),
           "light command maps to HA call");
    expect(light_call.domain == "light", "light call domain");
    expect(light_call.service == "turn_on", "light call service");
    expect(light_call.brightness.has_value() && *light_call.brightness == 128, "light brightness is passed");

    HaServiceCall ignored;
    expect(!registry.command_to_ha({3, true, true, std::nullopt}, &ignored, &error),
           "sensor command is rejected");

    ZigbeeReport report;
    expect(registry.state_to_zigbee({"binary_sensor.door", "on", std::nullopt, std::nullopt}, &report, &error),
           "binary sensor state maps to report");
    expect(report.endpoint_id == 4 && report.has_onoff && report.on, "binary sensor report fields");

    expect(registry.state_to_zigbee({"sensor.room_temperature", "22.5", std::nullopt, std::nullopt}, &report, &error),
           "numeric sensor state maps to report");
    expect(report.endpoint_id == 3 && report.numeric_value.has_value() && *report.numeric_value > 22.4,
           "sensor report numeric value");
}

void test_config_json_redaction()
{
    using namespace zigbee_mirror;

    BridgeConfig config;
    config.device_name = "Mirror \"A\"";
    config.setup_completed = true;
    config.home_assistant.url = "http://homeassistant.local:8123";
    config.home_assistant.token = "secret-token";
    config.home_assistant.token_configured = true;
    config.mappings = {
        {1, EntityDomain::Switch, SensorKind::Generic, "Kitchen\nSwitch", "switch.kitchen"},
    };

    const std::string json = config_to_redacted_json(config);
    expect(json.find("Mirror \\\"A\\\"") != std::string::npos, "device name is JSON escaped");
    expect(json.find("setupCompleted\":true") != std::string::npos, "setup completion is serialized");
    expect(json.find("tokenConfigured\":true") != std::string::npos, "token configured flag is present");
    expect(json.find("tlsMode\":\"system\"") != std::string::npos, "TLS mode is serialized");
    expect(json.find("webSocketTlsMode\":\"inherit\"") != std::string::npos, "WebSocket TLS mode is serialized");
    expect(json.find("connectAddress\":\"\"") != std::string::npos, "connect address is serialized");
    expect(json.find("Kitchen\\nSwitch") != std::string::npos, "mapping name is JSON escaped");
    expect(json.find("token") == json.find("tokenConfigured"), "no token value is serialized");
    expect(json.find("secret-token") == std::string::npos, "HA token value is redacted");

    config.home_assistant.tls_mode = "custom_ca";
    config.home_assistant.websocket_tls_mode = "custom_ca";
    config.home_assistant.ca_cert_pem = "-----BEGIN CERTIFICATE-----\\nMIIBtest\\n-----END CERTIFICATE-----";
    config.home_assistant.ca_cert_configured = true;
    const std::string backup_json = config_to_backup_json(config);
    expect(backup_json.find("secret-token") != std::string::npos, "backup JSON includes HA token");
    expect(backup_json.find("setupCompleted\":true") != std::string::npos, "backup JSON includes setup completion");
    expect(backup_json.find("webSocketTlsMode\":\"custom_ca\"") != std::string::npos, "backup JSON includes WebSocket TLS mode");
    expect(backup_json.find("caCertPem") != std::string::npos, "backup JSON includes custom CA field");
    expect(backup_json.find("BEGIN CERTIFICATE") != std::string::npos, "backup JSON includes custom CA value");
}

void test_config_json_parsing()
{
    using namespace zigbee_mirror;

    BridgeConfig config;
    config.setup_completed = true;
    config.home_assistant.token = "old-token";
    config.home_assistant.token_configured = true;

    std::string error;
    const std::string ca_cert =
        "-----BEGIN CERTIFICATE-----\\n"
        "MIIBtest\\n"
        "-----END CERTIFICATE-----";
    const std::string json = std::string("{\"deviceName\":\"Mirror B\","
        "\"ha\":{\"url\":\"https://ha.local:8123\",\"connectAddress\":\"192.168.1.50\",\"token\":\"new-token\","
        "\"tlsMode\":\"custom_ca\",\"webSocketTlsMode\":\"custom_ca\",\"caCertPem\":\"") + ca_cert + "\",\"skipCertCommonNameCheck\":true},"
        "\"mappings\":["
        "{\"endpointId\":1,\"domain\":\"switch\",\"name\":\"Switch\",\"entityId\":\"switch.shelly\"},"
        "{\"endpointId\":2,\"domain\":\"sensor\",\"sensorKind\":\"temperature\",\"name\":\"Temp\",\"entityId\":\"sensor.temp\"}"
        "]}";

    expect(apply_bridge_config_json(json, &config, &error), "config JSON parses");
    expect(config.device_name == "Mirror B", "device name is parsed");
    expect(config.setup_completed, "omitted setup completion preserves the stored value");
    expect(config.home_assistant.url == "https://ha.local:8123", "HA URL is parsed");
    expect(config.home_assistant.connect_address == "192.168.1.50", "HA connect address is parsed");
    expect(config.home_assistant.token == "new-token", "HA token is parsed for storage");
    expect(config.home_assistant.token_configured, "HA token configured flag is derived");
    expect(config.home_assistant.tls_mode == "custom_ca", "HA TLS mode is parsed");
    expect(config.home_assistant.websocket_tls_mode == "custom_ca", "HA WebSocket TLS mode is parsed");
    expect(config.home_assistant.ca_cert_configured, "HA custom CA configured flag is derived");
    expect(config.home_assistant.ca_cert_pem.find("BEGIN CERTIFICATE") != std::string::npos, "HA custom CA PEM is parsed");
    expect(config.home_assistant.skip_cert_common_name_check, "HA hostname check override is parsed");
    expect(config.mappings.size() == 2, "config mappings parse");
    expect(config.mappings[1].sensor_kind == SensorKind::Temperature, "sensor kind parses");

    expect(apply_bridge_config_json("{\"setupCompleted\":false}", &config, &error),
           "setup completion can be cleared");
    expect(!config.setup_completed, "setup completion clear is applied");
    expect(apply_bridge_config_json("{\"setupCompleted\":true}", &config, &error),
           "setup completion can be set");
    expect(config.setup_completed, "setup completion is applied");
    expect(!apply_bridge_config_json("{\"setupCompleted\":\"yes\"}", &config, &error),
           "setup completion rejects non-boolean values");

    expect(setup_required(BridgeConfig{}), "new bridge configuration requires setup");
    expect(!setup_required(config), "completed setup with HA credentials is ready");
    config.home_assistant.url.clear();
    expect(setup_required(config), "completed setup still requires a Home Assistant URL");
    config.home_assistant.url = "https://ha.local:8123";

    expect(apply_bridge_config_json("{\"ha\":{\"tokenConfigured\":false}}", &config, &error),
           "token can be cleared through tokenConfigured false");
    expect(config.home_assistant.token.empty() && !config.home_assistant.token_configured,
           "token clear is applied");

    expect(apply_bridge_config_json("{\"ha\":{\"tlsMode\":\"system\",\"webSocketTlsMode\":\"inherit\",\"caCertConfigured\":false,\"skipCertCommonNameCheck\":false}}",
                                    &config,
                                    &error),
           "custom CA can be cleared");
    expect(config.home_assistant.tls_mode == "system", "TLS mode can be reset");
    expect(config.home_assistant.websocket_tls_mode == "inherit", "WebSocket TLS mode can be reset");
    expect(config.home_assistant.ca_cert_pem.empty() && !config.home_assistant.ca_cert_configured,
           "custom CA clear is applied");
    expect(!config.home_assistant.skip_cert_common_name_check, "hostname check override can be disabled");

    expect(apply_bridge_config_json("{\"ha\":{\"webSocketTlsMode\":\"insecure\"}}", &config, &error),
           "WebSocket TLS mode can be set independently");
    expect(config.home_assistant.websocket_tls_mode == "insecure", "WebSocket insecure mode is stored");

    BridgeConfig missing_ca_config;
    expect(!apply_bridge_config_json("{\"ha\":{\"tlsMode\":\"custom_ca\"}}", &missing_ca_config, &error),
           "custom CA mode requires a configured certificate");
    BridgeConfig missing_ws_ca_config;
    expect(!apply_bridge_config_json("{\"ha\":{\"webSocketTlsMode\":\"custom_ca\"}}", &missing_ws_ca_config, &error),
           "WebSocket custom CA mode requires a configured certificate");
    expect(!apply_bridge_config_json("{\"ha\":{\"connectAddress\":\"http://192.168.1.50\"}}", &config, &error),
           "connect address rejects URL syntax");

    BridgeConfig connect_config;
    expect(apply_bridge_config_json("{\"ha\":{\"connectAddress\":\"192.168.1.50:8123\"}}", &connect_config, &error),
           "connect address accepts IPv4 with port");
    expect(connect_config.home_assistant.connect_address == "192.168.1.50:8123", "connect address port is preserved");
    expect(apply_bridge_config_json("{\"ha\":{\"connectAddress\":\"[fd00::50]:8123\"}}", &connect_config, &error),
           "connect address accepts bracketed IPv6 with port");
    expect(!apply_bridge_config_json("{\"ha\":{\"connectAddress\":\"192.168.1.50:abc\"}}", &connect_config, &error),
           "connect address rejects non-numeric port");
    expect(!apply_bridge_config_json("{\"ha\":{\"connectAddress\":\"192.168.1.50:70000\"}}", &connect_config, &error),
           "connect address rejects out-of-range port");

    std::vector<Mapping> mappings;
    expect(parse_mappings_json("{\"mappings\":[{\"endpoint_id\":3,\"entity_id\":\"light.lamp\",\"domain\":\"light\",\"name\":\"Lamp\"}]}",
                               &mappings,
                               &error),
           "mappings JSON parses object wrapper");
    expect(mappings.size() == 1 && mappings[0].endpoint_id == 3, "mapping endpoint parsed");

    expect(!parse_mappings_json("[{\"endpointId\":1,\"domain\":\"switch\",\"name\":\"A\",\"entityId\":\"switch.a\"},"
                                "{\"endpointId\":1,\"domain\":\"switch\",\"name\":\"B\",\"entityId\":\"switch.b\"}]",
                                &mappings,
                                &error),
           "duplicate endpoint is rejected while parsing mappings");
}

void test_ha_websocket_message_generation()
{
    using namespace zigbee_mirror;

    expect(ha_auth_message("abc\"123") == "{\"type\":\"auth\",\"access_token\":\"abc\\\"123\"}",
           "auth message escapes token");
    expect(ha_get_states_message(7) == "{\"id\":7,\"type\":\"get_states\"}",
           "get_states message shape");
    expect(ha_subscribe_state_changed_message(8).find("\"event_type\":\"state_changed\"") != std::string::npos,
           "subscribe message includes event type");

    HaWsMessage ws_message;
    std::string error;
    expect(parse_ha_ws_message("{\"type\":\"auth_required\",\"ha_version\":\"2026.7.0\"}", &ws_message, &error),
           "auth_required websocket message parses");
    expect(ws_message.type == HaWsMessageType::AuthRequired, "auth_required message type");

    expect(parse_ha_ws_message("{\"id\":8,\"type\":\"result\",\"success\":true,\"result\":null}",
                               &ws_message,
                               &error),
           "websocket result message parses");
    expect(ws_message.type == HaWsMessageType::Result && ws_message.id == 8 && ws_message.success,
           "websocket result fields");

    const char *state_changed =
        "{\"id\":8,\"type\":\"event\",\"event\":{\"event_type\":\"state_changed\",\"data\":{"
        "\"entity_id\":\"switch.shelly\","
        "\"new_state\":{\"entity_id\":\"switch.shelly\",\"state\":\"on\",\"attributes\":{\"brightness\":127}},"
        "\"old_state\":{\"entity_id\":\"switch.shelly\",\"state\":\"off\"}}}}";
    expect(parse_ha_ws_message(state_changed, &ws_message, &error),
           "state_changed websocket message parses");
    expect(ws_message.type == HaWsMessageType::StateChanged &&
               ws_message.has_state &&
               ws_message.state.entity_id == "switch.shelly" &&
               ws_message.state.state == "on" &&
               ws_message.state.brightness.has_value() &&
               *ws_message.state.brightness == 127,
           "state_changed websocket message extracts new state");

    HaServiceCall switch_call;
    switch_call.endpoint_id = 1;
    switch_call.domain = "switch";
    switch_call.service = "turn_off";
    switch_call.entity_id = "switch.shelly";
    expect(ha_call_service_message(9, switch_call) ==
               "{\"id\":9,\"type\":\"call_service\",\"domain\":\"switch\",\"service\":\"turn_off\",\"target\":{\"entity_id\":\"switch.shelly\"}}",
           "switch service call message shape");

    HaServiceCall light_call;
    light_call.endpoint_id = 2;
    light_call.domain = "light";
    light_call.service = "turn_on";
    light_call.entity_id = "light.lamp";
    light_call.brightness = 127;
    expect(ha_call_service_message(10, light_call).find("\"brightness\":127") != std::string::npos,
           "light brightness service data is included");
}

void test_ha_rest_state_parsing()
{
    using namespace zigbee_mirror;

    const std::string states =
        "["
        "{\"entity_id\":\"switch.kitchen\",\"state\":\"on\",\"attributes\":{\"friendly_name\":\"Kitchen switch\"}},"
        "{\"entity_id\":\"sensor.room_temp\",\"state\":\"22.5\",\"attributes\":{\"friendly_name\":\"Room temp\",\"device_class\":\"temperature\",\"unit_of_measurement\":\"°C\"}},"
        "{\"entity_id\":\"light.lamp\",\"state\":\"off\",\"attributes\":{}},"
        "{\"entity_id\":\"automation.skip\",\"state\":\"on\",\"attributes\":{}}"
        "]";

    std::vector<HaEntityInfo> entities;
    std::string error;
    expect(parse_ha_states_json(states, EntityDomain::Switch, &entities, &error), "HA switch states parse");
    expect(entities.size() == 1, "HA states are filtered by domain");
    expect(entities[0].entity_id == "switch.kitchen", "HA entity id parsed");
    expect(entities[0].name == "Kitchen switch", "HA friendly name parsed");

    HaEntityInfo single_entity;
    bool matched = false;
    expect(parse_ha_state_object_json("{\"entity_id\":\"sensor.room_temp\",\"state\":\"22.5\",\"attributes\":{\"friendly_name\":\"Room temp\",\"device_class\":\"temperature\",\"unit_of_measurement\":\"°C\"}}",
                                      EntityDomain::Sensor,
                                      &single_entity,
                                      &matched,
                                      &error),
           "single HA state object parses");
    expect(matched, "single HA state object matches requested domain");
    expect(single_entity.entity_id == "sensor.room_temp", "single HA state entity id parsed");
    expect(single_entity.sensor_kind == SensorKind::Temperature, "single HA state sensor kind inferred");

    expect(parse_ha_states_json(states, EntityDomain::Sensor, &entities, &error), "HA sensor states parse");
    expect(entities.size() == 1, "HA sensor filter count");
    expect(entities[0].sensor_kind == SensorKind::Temperature, "HA sensor kind inferred");

    const std::string json = ha_entities_to_json(entities);
    expect(json.find("\"entityId\":\"sensor.room_temp\"") != std::string::npos, "HA entity JSON serializes entity id");
    expect(json.find("\"sensorKind\":\"temperature\"") != std::string::npos, "HA entity JSON serializes sensor kind");
}

void test_zigbee_endpoint_plans()
{
    using namespace zigbee_mirror;

    ZigbeeEndpointPlan plan;
    std::string error;

    expect(make_zigbee_endpoint_plan({1, EntityDomain::Switch, SensorKind::Generic, "Switch", "switch.shelly"}, &plan, &error),
           "switch endpoint plan is created");
    expect(plan.device_id == zcl::kDeviceMainsPowerOutlet, "switch uses mains power outlet device");
    expect(plan.server_clusters.back() == zcl::kClusterOnOff, "switch exposes on/off cluster");

    expect(make_zigbee_endpoint_plan({2, EntityDomain::Light, SensorKind::Generic, "Lamp", "light.lamp"}, &plan, &error),
           "light endpoint plan is created");
    expect(plan.device_id == zcl::kDeviceOnOffLight, "light uses on/off light device");
    expect(plan.server_clusters.back() == zcl::kClusterOnOff, "light exposes on/off cluster");

    expect(make_zigbee_endpoint_plan({3, EntityDomain::Sensor, SensorKind::Temperature, "Temp", "sensor.temp"}, &plan, &error),
           "temperature sensor endpoint plan is created");
    expect(plan.server_clusters.back() == zcl::kClusterTemperatureMeasurement, "temperature cluster selected");

    expect(!make_zigbee_endpoint_plan({4, EntityDomain::Sensor, SensorKind::Generic, "Generic", "sensor.generic"}, &plan, &error),
           "generic sensor endpoint plan is rejected until kind is known");
}

void test_update_manifests()
{
    using namespace zigbee_mirror;

    const std::string payload =
        "{\"schemaVersion\":1,\"channel\":\"beta\","
        "\"bundleVersion\":\"0.4.0-beta.142+g7ac38f1\","
        "\"commit\":\"7ac38f1\",\"publishedAt\":\"2026-07-21T08:00:00Z\","
        "\"protocolVersion\":1,\"releaseNotes\":\"Automated beta build\","
        "\"p4\":{\"version\":\"0.4.0-beta.142+g7ac38f1\","
        "\"url\":\"https://github.com/example/releases/download/beta/firmware.p4.bin\","
        "\"size\":1234,\"sha256\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"},"
        "\"h2\":{\"version\":\"0.4.0-beta.142+g7ac38f1\","
        "\"url\":\"https://github.com/example/releases/download/beta/firmware.h2.bin\","
        "\"size\":567,\"sha256\":\"BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB\"}}";

    UpdateManifest manifest;
    std::string error;
    expect(parse_update_manifest_payload(payload, UpdateChannel::Beta, &manifest, &error),
           "beta update manifest parses");
    expect(manifest.bundle_version == "0.4.0-beta.142+g7ac38f1" &&
               manifest.p4.size == 1234 &&
               manifest.h2.sha256 == "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
           "update manifest fields are normalized");
    expect(!parse_update_manifest_payload(payload, UpdateChannel::Stable, &manifest, &error),
           "beta manifest is rejected by stable channel");

    expect(compare_firmware_versions("0.4.0", "0.4.0-beta.142+g7ac38f1") > 0,
           "stable release sorts after prerelease");
    expect(compare_firmware_versions("0.4.0-beta.143", "0.4.0-beta.142") > 0,
           "numeric beta build versions sort numerically");
    expect(compare_firmware_versions("0.4.0-beta.1+g7ac38f1",
                                     "0.4.0-0.local+20260721.080000") > 0,
           "beta release sorts after a local build of the same planned version");
    expect(compare_firmware_versions("0.10.0", "0.9.9") > 0,
           "semantic core versions sort numerically");
    expect(!update_version_is_newer("0.4.0+other-build", "0.4.0+current-build"),
           "build metadata does not create a newer version");
}

void test_mqtt_telemetry()
{
    using namespace zigbee_mirror;

    std::string error;
    expect(validate_mqtt_topic_prefix("zigbee-mirror/aabbccddeeff", 128, &error),
           "valid MQTT base topic is accepted");
    expect(!validate_mqtt_topic_prefix("zigbee-mirror/+", 128, &error),
           "MQTT topic wildcard is rejected");
    expect(!validate_mqtt_topic_prefix("/zigbee-mirror", 128, &error),
           "MQTT topic leading slash is rejected");

    MqttTelemetry telemetry;
    telemetry.bridge_ready = true;
    telemetry.ha_connected = true;
    telemetry.h2_connected = true;
    telemetry.zigbee_joined = true;
    telemetry.mapping_count = 4;
    telemetry.active_endpoint_count = 4;
    telemetry.stale_endpoint_count = 1;
    telemetry.sync_problem = true;
    telemetry.p4_version = "0.2.1-beta.7";
    telemetry.h2_version = "0.2.1-beta.7";
    telemetry.last_error = "H2 \"late\"";
    const std::string state = mqtt_telemetry_to_json(telemetry);
    json::Value state_root;
    expect(json::parse(state, &state_root, &error), "MQTT telemetry is valid JSON");
    expect(state.find("\"bridge_ready\":true") != std::string::npos,
           "MQTT telemetry includes bridge readiness");
    expect(state.find("\"mapping_count\":4") != std::string::npos,
           "MQTT telemetry includes mapping count");
    expect(state.find("H2 \\\"late\\\"") != std::string::npos,
           "MQTT telemetry escapes errors");

    const std::string discovery = mqtt_device_discovery_to_json(
        "zigbee_mirror_aabbccddeeff",
        "Zigbee Mirror",
        "zigbee-mirror/aabbccddeeff",
        "0.2.1-beta.7");
    json::Value discovery_root;
    expect(json::parse(discovery, &discovery_root, &error), "MQTT discovery is valid JSON");
    const json::Value *components = json::field(discovery_root, "components");
    expect(components != nullptr && components->type == json::Value::Type::Object &&
               components->object_value.size() == 14,
           "MQTT discovery exposes the expected 14 diagnostic entities");
    expect(discovery.find("\"components\"") != std::string::npos,
           "MQTT discovery uses device discovery components");
    expect(discovery.find("\"p\":\"binary_sensor\"") != std::string::npos,
           "MQTT discovery includes binary sensors");
    expect(discovery.find("zigbee-mirror/aabbccddeeff/state") != std::string::npos,
           "MQTT discovery references the shared state topic");
    expect(discovery.find("zigbee-mirror/aabbccddeeff/availability") != std::string::npos,
           "MQTT discovery references retained availability");
    expect(discovery.find("\"origin\"") != std::string::npos,
           "MQTT discovery includes required origin metadata");
}

} // namespace

int main()
{
    test_mapping_validation();
    test_uart_frame_round_trip();
    test_endpoint_config_payload();
    test_uart_crc_error();
    test_ota_protocol_payloads();
    test_bridge_logic();
    test_config_json_redaction();
    test_config_json_parsing();
    test_ha_websocket_message_generation();
    test_ha_rest_state_parsing();
    test_zigbee_endpoint_plans();
    test_update_manifests();
    test_mqtt_telemetry();

    if (failures != 0) {
        std::cerr << failures << " test(s) failed\n";
        return EXIT_FAILURE;
    }

    std::cout << "native tests passed\n";
    return EXIT_SUCCESS;
}
