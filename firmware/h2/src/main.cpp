#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "esp_app_desc.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "mbedtls/sha256.h"
#include "nvs_flash.h"

#include "zigbee_mirror/mapping.h"
#include "zigbee_mirror/ota_protocol.h"
#include "zigbee_mirror/uart_frame.h"
#include "zigbee_mirror/zigbee_endpoint_plan.h"

#if __has_include("esp_zigbee_core.h")
#include "ha/esp_zigbee_ha_standard.h"
#include "esp_zigbee_core.h"
#include "esp_zigbee_attribute.h"
#include "zcl/esp_zigbee_zcl_command.h"
#include "zdo/esp_zigbee_zdo_command.h"
#define ZM_HAS_ESP_ZIGBEE 1
#else
#define ZM_HAS_ESP_ZIGBEE 0
#endif

namespace {

constexpr const char *kTag = "h2_zigbee";

#ifndef ZM_FIRMWARE_NAME
#define ZM_FIRMWARE_NAME "zigbee-mirror-h2"
#endif

#ifndef ZM_FIRMWARE_BASE_VERSION
#define ZM_FIRMWARE_BASE_VERSION "0.1.0"
#endif

#ifndef ZM_FIRMWARE_VERSION
#define ZM_FIRMWARE_VERSION ZM_FIRMWARE_BASE_VERSION
#endif

#ifndef ZM_BUILD_TIMESTAMP
#define ZM_BUILD_TIMESTAMP "unknown"
#endif

#ifndef ZM_H2_UART_PORT
#define ZM_H2_UART_PORT 1
#endif

#ifndef ZM_H2_UART_TX_GPIO
#define ZM_H2_UART_TX_GPIO 24
#endif

#ifndef ZM_H2_UART_RX_GPIO
#define ZM_H2_UART_RX_GPIO 23
#endif

#ifndef ZM_H2_UART_BAUD
#define ZM_H2_UART_BAUD 115200
#endif

#ifndef ZM_H2_UART_RX_BUFFER_SIZE
#define ZM_H2_UART_RX_BUFFER_SIZE 4096
#endif

#ifndef ZM_H2_UART_TX_BUFFER_SIZE
#define ZM_H2_UART_TX_BUFFER_SIZE 2048
#endif

#ifndef ZM_H2_UART_TASK_STACK_SIZE
#define ZM_H2_UART_TASK_STACK_SIZE 8192
#endif

#ifndef ZM_H2_DEBUG_TASK_STACK_SIZE
#define ZM_H2_DEBUG_TASK_STACK_SIZE 3072
#endif

#ifndef ZM_H2_DEBUG_HEARTBEAT_MS
#define ZM_H2_DEBUG_HEARTBEAT_MS 5000
#endif

#ifndef ZM_H2_STATE_HEARTBEAT_MS
#define ZM_H2_STATE_HEARTBEAT_MS 10000
#endif

#ifndef ZM_H2_UART_VERBOSE_LOGS
#define ZM_H2_UART_VERBOSE_LOGS 0
#endif

#ifndef ZM_H2_ZIGBEE_TASK_STACK_SIZE
#define ZM_H2_ZIGBEE_TASK_STACK_SIZE 8192
#endif

#ifndef ZM_H2_ZIGBEE_ENDPOINT_WAIT_MS
#define ZM_H2_ZIGBEE_ENDPOINT_WAIT_MS 500
#endif

#ifndef ZM_H2_ZIGBEE_BDB_SCAN_DURATION
#define ZM_H2_ZIGBEE_BDB_SCAN_DURATION 5
#endif

#ifndef ZM_H2_ZIGBEE_STEERING_RETRY_MS
#define ZM_H2_ZIGBEE_STEERING_RETRY_MS 5000
#endif

#ifndef ZM_H2_ZIGBEE_SCAN_DURATION
#define ZM_H2_ZIGBEE_SCAN_DURATION 5
#endif

constexpr uint32_t kH2RestartDelayMs = 750;
constexpr size_t kUartReadBufferSize = 256;
constexpr size_t kRuntimeMaxPayloadSize = 32768;
constexpr const char *kEndpointConfigNvsNamespace = "endpoint_cfg";
constexpr const char *kEndpointConfigNvsPayloadKey = "payload";

#if ZM_HAS_ESP_ZIGBEE
constexpr bool kZigbeeInstallCodePolicy = false;
constexpr uint8_t kZigbeeRouterMaxChildren = 10;
constexpr uint8_t kZigbeeBdbScanDuration = ZM_H2_ZIGBEE_BDB_SCAN_DURATION;
constexpr uint8_t kZigbeeDiagnosticScanDuration = ZM_H2_ZIGBEE_SCAN_DURATION;
constexpr uint32_t kZigbeeSteeringRetryMs = ZM_H2_ZIGBEE_STEERING_RETRY_MS;
constexpr uint32_t kZigbeeScanTimeoutMarginMs = 10000;
constexpr size_t kZigbeeScanMaxNetworks = 8;
constexpr uint16_t kZigbeeCoordinatorShortAddress = 0x0000;
constexpr uint8_t kZigbeeCoordinatorEndpoint = 1;
constexpr uint16_t kZigbeeInvalidShortAddress = 0xffff;
constexpr const char *kZigbeeManufacturerName = "\x07"
                                                "Jurkovi";
constexpr const char *kZigbeeModelIdentifier = "\x10"
                                               "HA Zigbee Mirror";
#endif

struct H2OtaSession {
    bool active = false;
    esp_ota_handle_t handle = 0;
    const esp_partition_t *partition = nullptr;
    uint32_t expected_size = 0;
    uint32_t written = 0;
    bool expected_sha_set = false;
    std::array<uint8_t, zigbee_mirror::ota_protocol::kSha256Size> expected_sha = {};
    bool sha_initialized = false;
    mbedtls_sha256_context sha = {};
};

struct H2ReportedEndpointState {
    bool valid = false;
    bool on = false;
};

H2OtaSession g_ota;
uint32_t g_uart_rx_bytes = 0;
uint32_t g_uart_rx_frames = 0;
uint32_t g_uart_rx_invalid_frames = 0;
uint32_t g_uart_info_requests = 0;
SemaphoreHandle_t g_uart_tx_lock = nullptr;
std::vector<zigbee_mirror::Mapping> g_endpoint_config;
SemaphoreHandle_t g_endpoint_config_lock = nullptr;
uint8_t g_endpoint_config_count = 0;
uint32_t g_endpoint_config_revision = 0;
uint32_t g_endpoint_config_applied_ms = 0;
uint32_t g_endpoint_config_errors = 0;
bool g_zigbee_platform_configured = false;
bool g_zigbee_task_started = false;
bool g_zigbee_started = false;
bool g_zigbee_joined = false;
bool g_zigbee_restart_required = false;
bool g_zigbee_waiting_for_config = false;
bool g_zigbee_stack_ready = false;
bool g_zigbee_pairing_requested = false;
bool g_zigbee_pairing_active = false;
uint16_t g_zigbee_pairing_window_s = 0;
uint64_t g_zigbee_pairing_deadline_ms = 0;
uint8_t g_zigbee_endpoint_id = 0;
std::array<uint8_t, 255> g_zigbee_active_endpoint_ids = {};
uint8_t g_zigbee_active_endpoint_count = 0;
uint32_t g_zigbee_commands_received = 0;
uint32_t g_zigbee_p4_state_reports_received = 0;
uint32_t g_zigbee_p4_state_reports_applied = 0;
uint32_t g_zigbee_p4_state_reports_failed = 0;
uint32_t g_zigbee_onoff_reports_sent = 0;
uint32_t g_zigbee_onoff_reports_failed = 0;
uint16_t g_zigbee_command_sequence = 40000;
uint16_t g_zigbee_state_sequence = 50000;
bool g_zigbee_applying_p4_state = false;
uint8_t g_zigbee_applying_p4_state_endpoint = 0;
std::array<H2ReportedEndpointState, 256> g_zigbee_reported_endpoint_states = {};
portMUX_TYPE g_zigbee_reported_endpoint_state_lock = portMUX_INITIALIZER_UNLOCKED;
bool g_zigbee_factory_new = false;
bool g_zigbee_unpair_reset_scheduled = false;
uint16_t g_zigbee_pan_id = 0;
uint8_t g_zigbee_channel = 0;
uint16_t g_zigbee_short_address = 0;
uint32_t g_zigbee_last_signal = 0;
uint32_t g_zigbee_last_status = 0;
char g_zigbee_last_signal_name[64] = "none";
char g_zigbee_last_status_name[32] = "none";
char g_zigbee_last_event[160] = "no Zigbee signal yet";
SemaphoreHandle_t g_zigbee_scan_lock = nullptr;
bool g_zigbee_scan_active = false;
uint32_t g_zigbee_scan_channel_mask = 0;
uint8_t g_zigbee_scan_duration = 0;
uint32_t g_zigbee_scan_started_ms = 0;
uint32_t g_zigbee_scan_completed_ms = 0;
uint32_t g_zigbee_scan_status = 0;
char g_zigbee_scan_status_name[32] = "none";
char g_zigbee_scan_last_event[160] = "no scan yet";
std::vector<zigbee_mirror::ota_protocol::ZigbeeScanNetwork> g_zigbee_scan_networks;
uint8_t g_zigbee_scan_generation = 0;

uint64_t runtime_uptime_ms()
{
    return static_cast<uint64_t>(esp_timer_get_time() / 1000ULL);
}

uint16_t normalize_zigbee_pairing_window(uint16_t requested_seconds)
{
    if (requested_seconds == 0) {
        return zigbee_mirror::ota_protocol::kZigbeePairDefaultWindowSeconds;
    }
    return std::clamp<uint16_t>(requested_seconds,
                                zigbee_mirror::ota_protocol::kZigbeePairMinWindowSeconds,
                                zigbee_mirror::ota_protocol::kZigbeePairMaxWindowSeconds);
}

#if ZM_HAS_ESP_ZIGBEE
const char *zigbee_bdb_status_name(esp_zb_bdb_commissioning_status_t status)
{
    switch (status) {
    case ESP_ZB_BDB_STATUS_SUCCESS:
        return "SUCCESS";
    case ESP_ZB_BDB_STATUS_IN_PROGRESS:
        return "IN_PROGRESS";
    case ESP_ZB_BDB_STATUS_NOT_AA_CAPABLE:
        return "NOT_AA_CAPABLE";
    case ESP_ZB_BDB_STATUS_NO_NETWORK:
        return "NO_NETWORK";
    case ESP_ZB_BDB_STATUS_TARGET_FAILURE:
        return "TARGET_FAILURE";
    case ESP_ZB_BDB_STATUS_FORMATION_FAILURE:
        return "FORMATION_FAILURE";
    case ESP_ZB_BDB_STATUS_NO_IDENTIFY_QUERY_RESPONSE:
        return "NO_IDENTIFY_QUERY_RESPONSE";
    case ESP_ZB_BDB_STATUS_BINDING_TABLE_FULL:
        return "BINDING_TABLE_FULL";
    case ESP_ZB_BDB_STATUS_NO_SCAN_RESPONSE:
        return "NO_SCAN_RESPONSE";
    case ESP_ZB_BDB_STATUS_NOT_PERMITTED:
        return "NOT_PERMITTED";
    case ESP_ZB_BDB_STATUS_TCLK_EX_FAILURE:
        return "TCLK_EX_FAILURE";
    case ESP_ZB_BDB_STATUS_NOT_ON_A_NETWORK:
        return "NOT_ON_A_NETWORK";
    case ESP_ZB_BDB_STATUS_ON_A_NETWORK:
        return "ON_A_NETWORK";
    case ESP_ZB_BDB_STATUS_CANCELLED:
        return "CANCELLED";
    case ESP_ZB_BDB_STATUS_DEV_ANNCE_SEND_FAILURE:
        return "DEV_ANNCE_SEND_FAILURE";
    default:
        return "UNKNOWN";
    }
}

const char *zigbee_zdp_status_name(esp_zb_zdp_status_t status)
{
    switch (status) {
    case ESP_ZB_ZDP_STATUS_SUCCESS:
        return "SUCCESS";
    case ESP_ZB_ZDP_STATUS_TIMEOUT:
        return "TIMEOUT";
    case ESP_ZB_ZDP_STATUS_NOT_PERMITTED:
        return "NOT_PERMITTED";
    case ESP_ZB_ZDP_STATUS_NOT_SUPPORTED:
        return "NOT_SUPPORTED";
    case ESP_ZB_ZDP_STATUS_INVALID_INDEX:
        return "INVALID_INDEX";
    case ESP_ZB_ZDP_STATUS_TABLE_FULL:
        return "TABLE_FULL";
    default:
        return "ZDP_ERROR";
    }
}

void set_zigbee_last_event(const char *event)
{
    std::snprintf(g_zigbee_last_event,
                  sizeof(g_zigbee_last_event),
                  "%s",
                  event != nullptr ? event : "");
}

void record_zigbee_signal(esp_zb_app_signal_type_t signal_type,
                          esp_err_t status,
                          const char *event)
{
    const char *signal_name = esp_zb_zdo_signal_to_string(signal_type);
    g_zigbee_last_signal = static_cast<uint32_t>(signal_type);
    g_zigbee_last_status = static_cast<uint32_t>(status);
    std::snprintf(g_zigbee_last_signal_name,
                  sizeof(g_zigbee_last_signal_name),
                  "%s",
                  signal_name != nullptr ? signal_name : "unknown");
    std::snprintf(g_zigbee_last_status_name,
                  sizeof(g_zigbee_last_status_name),
                  "%s",
                  esp_err_to_name(status));
    set_zigbee_last_event(event);
}

void update_zigbee_network_snapshot()
{
    g_zigbee_pan_id = esp_zb_get_pan_id();
    g_zigbee_channel = esp_zb_get_current_channel();
    g_zigbee_short_address = esp_zb_get_short_address();
}

void clear_zigbee_network_snapshot()
{
    g_zigbee_pan_id = 0;
    g_zigbee_channel = 0;
    g_zigbee_short_address = 0;
}

void request_zigbee_device_announcement(const char *reason)
{
    if (!g_zigbee_joined) {
        ESP_LOGD(kTag,
                 "Zigbee device announcement skipped before join: reason=%s",
                 reason != nullptr ? reason : "unknown");
        return;
    }

    esp_zb_zdo_device_announcement_req();
    char event[160] = {};
    std::snprintf(event,
                  sizeof(event),
                  "Zigbee device announcement requested: reason=%s short=0x%04hx channel=%u",
                  reason != nullptr ? reason : "unknown",
                  g_zigbee_short_address,
                  static_cast<unsigned>(g_zigbee_channel));
    set_zigbee_last_event(event);
    ESP_LOGI(kTag, "%s", event);
}

bool zigbee_ieee_address_is_local(const esp_zb_ieee_addr_t address)
{
    esp_zb_ieee_addr_t local = {};
    esp_zb_get_long_address(local);
    return std::memcmp(address, local, sizeof(local)) == 0;
}

void set_zigbee_scan_last_event_locked(const char *event)
{
    std::snprintf(g_zigbee_scan_last_event,
                  sizeof(g_zigbee_scan_last_event),
                  "%s",
                  event != nullptr ? event : "");
}
#endif

esp_err_t apply_zigbee_onoff_state_from_p4(uint8_t endpoint_id, bool on);

uint16_t zigbee_pairing_remaining_seconds()
{
    if (!g_zigbee_pairing_active || g_zigbee_pairing_deadline_ms == 0) {
        return 0;
    }

    const uint64_t now_ms = runtime_uptime_ms();
    if (now_ms >= g_zigbee_pairing_deadline_ms) {
        return 0;
    }

    const uint64_t remaining_ms = g_zigbee_pairing_deadline_ms - now_ms;
    return static_cast<uint16_t>((remaining_ms + 999ULL) / 1000ULL);
}

void initialise_nvs()
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

void initialise_endpoint_config_runtime()
{
    if (g_uart_tx_lock == nullptr) {
        g_uart_tx_lock = xSemaphoreCreateMutex();
    }
    ESP_ERROR_CHECK(g_uart_tx_lock == nullptr ? ESP_ERR_NO_MEM : ESP_OK);

    if (g_endpoint_config_lock == nullptr) {
        g_endpoint_config_lock = xSemaphoreCreateMutex();
    }
    ESP_ERROR_CHECK(g_endpoint_config_lock == nullptr ? ESP_ERR_NO_MEM : ESP_OK);
}

void initialise_zigbee_scan_runtime()
{
#if ZM_HAS_ESP_ZIGBEE
    if (g_zigbee_scan_lock == nullptr) {
        g_zigbee_scan_lock = xSemaphoreCreateMutex();
    }
    ESP_ERROR_CHECK(g_zigbee_scan_lock == nullptr ? ESP_ERR_NO_MEM : ESP_OK);
#endif
}

std::vector<zigbee_mirror::Mapping> endpoint_config_snapshot()
{
    if (g_endpoint_config_lock != nullptr &&
        xSemaphoreTake(g_endpoint_config_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
        std::vector<zigbee_mirror::Mapping> snapshot = g_endpoint_config;
        xSemaphoreGive(g_endpoint_config_lock);
        return snapshot;
    }

    ESP_LOGW(kTag, "endpoint config snapshot failed: lock timeout");
    return {};
}

std::vector<zigbee_mirror::Mapping> onoff_endpoint_mappings(const std::vector<zigbee_mirror::Mapping> &mappings)
{
    std::vector<zigbee_mirror::Mapping> endpoints;
    endpoints.reserve(mappings.size());
    for (const zigbee_mirror::Mapping &mapping : mappings) {
        if (mapping.domain == zigbee_mirror::EntityDomain::Switch ||
            mapping.domain == zigbee_mirror::EntityDomain::Light) {
            endpoints.push_back(mapping);
        }
    }
    return endpoints;
}

bool zigbee_endpoint_is_active(uint8_t endpoint_id)
{
    const size_t count = std::min<size_t>(g_zigbee_active_endpoint_count, g_zigbee_active_endpoint_ids.size());
    for (size_t i = 0; i < count; ++i) {
        if (g_zigbee_active_endpoint_ids[i] == endpoint_id) {
            return true;
        }
    }
    return false;
}

std::vector<uint8_t> zigbee_active_endpoint_snapshot()
{
    const size_t count = std::min<size_t>(g_zigbee_active_endpoint_count, g_zigbee_active_endpoint_ids.size());
    std::vector<uint8_t> endpoints;
    endpoints.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        endpoints.push_back(g_zigbee_active_endpoint_ids[i]);
    }
    return endpoints;
}

void set_zigbee_active_endpoints(const std::vector<zigbee_mirror::Mapping> &mappings)
{
    const size_t count = std::min<size_t>(mappings.size(), g_zigbee_active_endpoint_ids.size());
    for (size_t i = 0; i < count; ++i) {
        g_zigbee_active_endpoint_ids[i] = mappings[i].endpoint_id;
    }
    g_zigbee_endpoint_id = count > 0 ? mappings[0].endpoint_id : 0;
    g_zigbee_active_endpoint_count = static_cast<uint8_t>(count);
}

esp_err_t save_endpoint_config_payload_to_nvs(const std::vector<zigbee_mirror::Mapping> &mappings)
{
    const std::vector<uint8_t> payload = zigbee_mirror::make_endpoint_config_payload(mappings);
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kEndpointConfigNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }

    err = nvs_set_blob(handle, kEndpointConfigNvsPayloadKey, payload.data(), payload.size());
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

esp_err_t read_endpoint_config_payload_from_nvs(std::vector<uint8_t> *payload)
{
    if (payload == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }

    payload->clear();
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kEndpointConfigNvsNamespace, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }

    size_t payload_size = 0;
    err = nvs_get_blob(handle, kEndpointConfigNvsPayloadKey, nullptr, &payload_size);
    if (err != ESP_OK) {
        nvs_close(handle);
        return err;
    }

    if (payload_size == 0 || payload_size > kRuntimeMaxPayloadSize) {
        nvs_close(handle);
        return ESP_ERR_INVALID_SIZE;
    }

    payload->resize(payload_size);
    err = nvs_get_blob(handle, kEndpointConfigNvsPayloadKey, payload->data(), &payload_size);
    nvs_close(handle);
    if (err != ESP_OK) {
        payload->clear();
        return err;
    }

    payload->resize(payload_size);
    return ESP_OK;
}

bool apply_endpoint_config_snapshot(std::vector<zigbee_mirror::Mapping> mappings, bool loaded_from_nvs)
{
    if (g_endpoint_config_lock == nullptr ||
        xSemaphoreTake(g_endpoint_config_lock, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ++g_endpoint_config_errors;
        ESP_LOGW(kTag, "endpoint config apply failed: config lock timeout");
        return false;
    }

    const size_t applied_count = mappings.size();
    g_endpoint_config = std::move(mappings);
    g_endpoint_config_count = static_cast<uint8_t>(std::min<size_t>(applied_count, 255));
    ++g_endpoint_config_revision;
    g_endpoint_config_applied_ms = static_cast<uint32_t>(runtime_uptime_ms());
    xSemaphoreGive(g_endpoint_config_lock);

    ESP_LOGI(kTag,
             "%s endpoint config: mappings=%u revision=%lu",
             loaded_from_nvs ? "loaded persisted" : "applied",
             static_cast<unsigned>(applied_count),
             static_cast<unsigned long>(g_endpoint_config_revision));
    return true;
}

void load_endpoint_config_from_nvs()
{
    std::vector<uint8_t> payload;
    esp_err_t err = read_endpoint_config_payload_from_nvs(&payload);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGI(kTag, "no persisted endpoint config found");
        return;
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "persisted endpoint config ignored: %s", esp_err_to_name(err));
        return;
    }

    zigbee_mirror::EndpointConfigPayload parsed;
    std::string error;
    if (!zigbee_mirror::parse_endpoint_config_payload(payload, &parsed, &error)) {
        ++g_endpoint_config_errors;
        ESP_LOGW(kTag, "persisted endpoint config ignored: %s", error.c_str());
        return;
    }

    apply_endpoint_config_snapshot(std::move(parsed.mappings), true);
}

void log_supported_endpoint_types()
{
    ESP_LOGI(kTag, "supported endpoint domains: %s, %s, %s, %s",
             zigbee_mirror::to_string(zigbee_mirror::EntityDomain::Switch),
             zigbee_mirror::to_string(zigbee_mirror::EntityDomain::Light),
             zigbee_mirror::to_string(zigbee_mirror::EntityDomain::Sensor),
             zigbee_mirror::to_string(zigbee_mirror::EntityDomain::BinarySensor));

    zigbee_mirror::ZigbeeEndpointPlan plan;
    std::string error;
    if (zigbee_mirror::make_zigbee_endpoint_plan(
            {1, zigbee_mirror::EntityDomain::Switch, zigbee_mirror::SensorKind::Generic, "Demo switch", "switch.demo"},
            &plan,
            &error)) {
        ESP_LOGI(kTag, "default endpoint plan: %s",
                 zigbee_mirror::describe_zigbee_endpoint_plan(plan).c_str());
    } else {
        ESP_LOGE(kTag, "default endpoint plan failed: %s", error.c_str());
    }
}

uart_port_t h2_uart_port()
{
    return static_cast<uart_port_t>(ZM_H2_UART_PORT);
}

void reset_ota_session_state()
{
    g_ota.active = false;
    g_ota.handle = 0;
    g_ota.partition = nullptr;
    g_ota.expected_size = 0;
    g_ota.written = 0;
    g_ota.expected_sha_set = false;
    g_ota.expected_sha.fill(0);
    g_ota.sha_initialized = false;
}

void abort_ota_session()
{
    if (g_ota.active && g_ota.handle != 0) {
        esp_ota_abort(g_ota.handle);
    }
    if (g_ota.sha_initialized) {
        mbedtls_sha256_free(&g_ota.sha);
    }
    reset_ota_session_state();
}

void finish_ota_session_state()
{
    if (g_ota.sha_initialized) {
        mbedtls_sha256_free(&g_ota.sha);
    }
    reset_ota_session_state();
}

zigbee_mirror::ota_protocol::InfoPayload make_runtime_info_payload()
{
    const esp_app_desc_t *app = esp_app_get_description();
    zigbee_mirror::ota_protocol::InfoPayload info;
    info.uptime_ms = static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
    info.ota_active = g_ota.active;
    info.ota_written = g_ota.written;
    info.ota_expected_size = g_ota.expected_size;
    info.firmware_name = ZM_FIRMWARE_NAME;
    info.firmware_version = ZM_FIRMWARE_VERSION;
    info.build_timestamp = ZM_BUILD_TIMESTAMP;
    if (app != nullptr && app->idf_ver[0] != '\0') {
        info.idf_version = app->idf_ver;
    }
    info.endpoint_count = g_endpoint_config_count;
    info.endpoint_config_revision = g_endpoint_config_revision;
#if ZM_HAS_ESP_ZIGBEE
    info.zigbee_role = "router";
    info.zigbee_routing_enabled = true;
    info.zigbee_started = g_zigbee_started;
    info.zigbee_joined = g_zigbee_joined;
    info.zigbee_restart_required = g_zigbee_restart_required;
    info.zigbee_waiting_for_config = g_zigbee_waiting_for_config;
    info.zigbee_endpoint_id = g_zigbee_endpoint_id;
    info.zigbee_active_endpoints = zigbee_active_endpoint_snapshot();
    info.zigbee_commands_received = g_zigbee_commands_received;
    info.zigbee_pairing_requested = g_zigbee_pairing_requested;
    info.zigbee_pairing_active = g_zigbee_pairing_active;
    info.zigbee_pairing_window_s = g_zigbee_pairing_window_s;
    info.zigbee_pairing_remaining_s = zigbee_pairing_remaining_seconds();
    info.zigbee_factory_new = g_zigbee_factory_new;
    info.zigbee_pan_id = g_zigbee_pan_id;
    info.zigbee_channel = g_zigbee_channel;
    info.zigbee_short_address = g_zigbee_short_address;
    info.zigbee_last_signal = g_zigbee_last_signal;
    info.zigbee_last_status = g_zigbee_last_status;
    info.zigbee_last_signal_name = g_zigbee_last_signal_name;
    info.zigbee_last_status_name = g_zigbee_last_status_name;
    info.zigbee_last_event = g_zigbee_last_event;
    if (g_zigbee_scan_lock != nullptr &&
        xSemaphoreTake(g_zigbee_scan_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        info.zigbee_scan_active = g_zigbee_scan_active;
        info.zigbee_scan_channel_mask = g_zigbee_scan_channel_mask;
        info.zigbee_scan_duration = g_zigbee_scan_duration;
        info.zigbee_scan_started_ms = g_zigbee_scan_started_ms;
        info.zigbee_scan_completed_ms = g_zigbee_scan_completed_ms;
        info.zigbee_scan_status = g_zigbee_scan_status;
        info.zigbee_scan_status_name = g_zigbee_scan_status_name;
        info.zigbee_scan_last_event = g_zigbee_scan_last_event;
        info.zigbee_scan_networks = g_zigbee_scan_networks;
        xSemaphoreGive(g_zigbee_scan_lock);
    }
#else
    info.zigbee_role = "unavailable";
#endif
    return info;
}

esp_err_t send_uart_frame(zigbee_mirror::FrameType type, uint16_t sequence, const std::vector<uint8_t> &payload)
{
    const std::vector<uint8_t> frame = zigbee_mirror::encode_frame({type, sequence, payload});
    if (g_uart_tx_lock != nullptr &&
        xSemaphoreTake(g_uart_tx_lock, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    const int written = uart_write_bytes(h2_uart_port(),
                                         reinterpret_cast<const char *>(frame.data()),
                                         frame.size());
    if (written != static_cast<int>(frame.size())) {
        if (g_uart_tx_lock != nullptr) {
            xSemaphoreGive(g_uart_tx_lock);
        }
        ESP_LOGE(kTag,
                 "UART write failed: wanted=%u written=%d",
                 static_cast<unsigned>(frame.size()),
                 written);
        return ESP_FAIL;
    }

    const esp_err_t err = uart_wait_tx_done(h2_uart_port(), pdMS_TO_TICKS(1000));
    if (g_uart_tx_lock != nullptr) {
        xSemaphoreGive(g_uart_tx_lock);
    }
    return err;
}

uint16_t next_zigbee_state_sequence()
{
    const uint16_t sequence = g_zigbee_state_sequence++;
    if (g_zigbee_state_sequence < 50000) {
        g_zigbee_state_sequence = 50000;
    }
    return sequence;
}

void remember_zigbee_onoff_state(uint8_t endpoint_id, bool on)
{
    portENTER_CRITICAL(&g_zigbee_reported_endpoint_state_lock);
    g_zigbee_reported_endpoint_states[endpoint_id].valid = true;
    g_zigbee_reported_endpoint_states[endpoint_id].on = on;
    portEXIT_CRITICAL(&g_zigbee_reported_endpoint_state_lock);
}

esp_err_t send_zigbee_state_applied(uint16_t sequence, uint8_t endpoint_id, bool on)
{
    return send_uart_frame(zigbee_mirror::FrameType::StateApplied,
                           sequence,
                           zigbee_mirror::make_onoff_payload(endpoint_id, on));
}

void h2_state_heartbeat_task(void *arg)
{
    (void)arg;

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(ZM_H2_STATE_HEARTBEAT_MS));
        for (size_t endpoint_id = 1; endpoint_id < g_zigbee_reported_endpoint_states.size(); ++endpoint_id) {
            H2ReportedEndpointState state;
            portENTER_CRITICAL(&g_zigbee_reported_endpoint_state_lock);
            state = g_zigbee_reported_endpoint_states[endpoint_id];
            portEXIT_CRITICAL(&g_zigbee_reported_endpoint_state_lock);
            if (!state.valid) {
                continue;
            }

            const esp_err_t err = send_zigbee_state_applied(next_zigbee_state_sequence(),
                                                            static_cast<uint8_t>(endpoint_id),
                                                            state.on);
            if (err != ESP_OK) {
                ESP_LOGW(kTag,
                         "H2 state heartbeat failed: endpoint=%u state=%s err=%s",
                         static_cast<unsigned>(endpoint_id),
                         state.on ? "on" : "off",
                         esp_err_to_name(err));
            }
        }
    }
}

void send_status(uint16_t sequence, zigbee_mirror::StatusCode code, const char *message)
{
    const zigbee_mirror::FrameType type = code == zigbee_mirror::StatusCode::Error
                                             ? zigbee_mirror::FrameType::Error
                                             : zigbee_mirror::FrameType::Status;
    const esp_err_t err = send_uart_frame(type,
                                          sequence,
                                          zigbee_mirror::make_status_payload(code, message != nullptr ? message : ""));
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to send status frame: %s", esp_err_to_name(err));
    }
}

void send_ota_ack(uint16_t sequence, uint8_t command, uint8_t result, uint32_t offset, const char *message)
{
    const std::vector<uint8_t> payload =
        zigbee_mirror::ota_protocol::make_ack_payload(command, result, offset, message != nullptr ? message : "");
    const zigbee_mirror::FrameType type = result == zigbee_mirror::ota_protocol::kResultOk
                                              ? zigbee_mirror::FrameType::Status
                                              : zigbee_mirror::FrameType::Error;
    const esp_err_t err = send_uart_frame(type, sequence, payload);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to send OTA ack for %s: %s",
                 zigbee_mirror::ota_protocol::command_name(command),
                 esp_err_to_name(err));
    }
}

uint16_t next_zigbee_command_sequence()
{
    const uint16_t sequence = g_zigbee_command_sequence++;
    if (g_zigbee_command_sequence < 40000) {
        g_zigbee_command_sequence = 40000;
    }
    return sequence;
}

void send_zigbee_onoff_command_to_p4(uint8_t endpoint_id, bool on)
{
    const uint16_t sequence = next_zigbee_command_sequence();
    const esp_err_t err = send_uart_frame(zigbee_mirror::FrameType::ZigbeeCommand,
                                          sequence,
                                          zigbee_mirror::make_onoff_payload(endpoint_id, on));
    if (err == ESP_OK) {
        ESP_LOGI(kTag,
                 "Zigbee OnOff command forwarded to P4: seq=%u endpoint=%u state=%s",
                 sequence,
                 static_cast<unsigned>(endpoint_id),
                 on ? "on" : "off");
    } else {
        ESP_LOGW(kTag,
                 "failed to forward Zigbee OnOff command to P4: seq=%u endpoint=%u err=%s",
                 sequence,
                 static_cast<unsigned>(endpoint_id),
                 esp_err_to_name(err));
    }
}

void h2_restart_task(void *arg)
{
    const char *reason = static_cast<const char *>(arg);
    vTaskDelay(pdMS_TO_TICKS(kH2RestartDelayMs));
    ESP_LOGI(kTag, "restarting H2: %s", reason != nullptr ? reason : "requested");
    esp_restart();
}

bool schedule_h2_restart(const char *reason)
{
    if (xTaskCreate(h2_restart_task,
                    "h2_restart",
                    2048,
                    const_cast<char *>(reason),
                    tskIDLE_PRIORITY + 1,
                    nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to schedule H2 restart");
        return false;
    }
    return true;
}

void handle_ota_begin(const zigbee_mirror::Frame &frame)
{
    zigbee_mirror::ota_protocol::BeginPayload begin;
    if (!zigbee_mirror::ota_protocol::parse_begin_payload(frame.payload, &begin)) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandBegin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "bad begin payload");
        return;
    }

    if (begin.image_size == 0) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandBegin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "empty image");
        return;
    }

    abort_ota_session();

    const esp_partition_t *partition = esp_ota_get_next_update_partition(nullptr);
    if (partition == nullptr) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandBegin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "no OTA partition");
        return;
    }

    if (begin.image_size > partition->size) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandBegin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "image too large");
        return;
    }

    esp_ota_handle_t handle = 0;
    esp_err_t err = esp_ota_begin(partition, begin.image_size, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_ota_begin failed: %s", esp_err_to_name(err));
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandBegin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     esp_err_to_name(err));
        return;
    }

    mbedtls_sha256_init(&g_ota.sha);
    g_ota.sha_initialized = true;
    if (mbedtls_sha256_starts(&g_ota.sha, 0) != 0) {
        esp_ota_abort(handle);
        mbedtls_sha256_free(&g_ota.sha);
        reset_ota_session_state();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandBegin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "sha init failed");
        return;
    }

    g_ota.active = true;
    g_ota.handle = handle;
    g_ota.partition = partition;
    g_ota.expected_size = begin.image_size;
    g_ota.written = 0;
    if (!zigbee_mirror::ota_protocol::is_zero_sha256(begin.sha256.data())) {
        g_ota.expected_sha = begin.sha256;
        g_ota.expected_sha_set = true;
    }

    ESP_LOGI(kTag,
             "H2 OTA begin: %lu bytes -> partition %s @ 0x%lx",
             static_cast<unsigned long>(begin.image_size),
             partition->label,
             static_cast<unsigned long>(partition->address));
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandBegin,
                 zigbee_mirror::ota_protocol::kResultOk,
                 0,
                 "ready");
}

void handle_ota_chunk(const zigbee_mirror::Frame &frame)
{
    zigbee_mirror::ota_protocol::ChunkPayload chunk;
    if (!zigbee_mirror::ota_protocol::parse_chunk_payload(frame.payload, &chunk)) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandChunk,
                     zigbee_mirror::ota_protocol::kResultError,
                     g_ota.written,
                     "bad chunk payload");
        return;
    }

    if (!g_ota.active || g_ota.handle == 0) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandChunk,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "OTA not active");
        return;
    }

    if (chunk.size == 0 || chunk.data == nullptr) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandChunk,
                     zigbee_mirror::ota_protocol::kResultError,
                     g_ota.written,
                     "empty chunk");
        return;
    }

    if (chunk.offset != g_ota.written) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandChunk,
                     zigbee_mirror::ota_protocol::kResultError,
                     g_ota.written,
                     "unexpected offset");
        return;
    }

    if (chunk.size > g_ota.expected_size - g_ota.written) {
        abort_ota_session();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandChunk,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "chunk exceeds image size");
        return;
    }

    esp_err_t err = esp_ota_write(g_ota.handle, chunk.data, chunk.size);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_ota_write failed at %lu: %s",
                 static_cast<unsigned long>(g_ota.written),
                 esp_err_to_name(err));
        abort_ota_session();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandChunk,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     esp_err_to_name(err));
        return;
    }

    if (mbedtls_sha256_update(&g_ota.sha, chunk.data, chunk.size) != 0) {
        abort_ota_session();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandChunk,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "sha update failed");
        return;
    }

    g_ota.written += static_cast<uint32_t>(chunk.size);
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandChunk,
                 zigbee_mirror::ota_protocol::kResultOk,
                 g_ota.written,
                 "written");
}

void handle_ota_end(const zigbee_mirror::Frame &frame)
{
    zigbee_mirror::ota_protocol::EndPayload end;
    if (!zigbee_mirror::ota_protocol::parse_end_payload(frame.payload, &end)) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandEnd,
                     zigbee_mirror::ota_protocol::kResultError,
                     g_ota.written,
                     "bad end payload");
        return;
    }

    if (!g_ota.active || g_ota.handle == 0 || g_ota.partition == nullptr) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandEnd,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "OTA not active");
        return;
    }

    if (end.image_size != g_ota.expected_size || g_ota.written != g_ota.expected_size) {
        const uint32_t written = g_ota.written;
        abort_ota_session();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandEnd,
                     zigbee_mirror::ota_protocol::kResultError,
                     written,
                     "image size mismatch");
        return;
    }

    std::array<uint8_t, zigbee_mirror::ota_protocol::kSha256Size> actual_sha = {};
    if (mbedtls_sha256_finish(&g_ota.sha, actual_sha.data()) != 0) {
        abort_ota_session();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandEnd,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "sha finish failed");
        return;
    }
    mbedtls_sha256_free(&g_ota.sha);
    g_ota.sha_initialized = false;

    const bool end_sha_set = !zigbee_mirror::ota_protocol::is_zero_sha256(end.sha256.data());
    const std::array<uint8_t, zigbee_mirror::ota_protocol::kSha256Size> expected_sha =
        end_sha_set ? end.sha256 : g_ota.expected_sha;
    const bool should_check_sha = end_sha_set || g_ota.expected_sha_set;

    if (should_check_sha && actual_sha != expected_sha) {
        abort_ota_session();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandEnd,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "sha mismatch");
        return;
    }

    const esp_partition_t *partition = g_ota.partition;
    esp_err_t err = esp_ota_end(g_ota.handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_ota_end failed: %s", esp_err_to_name(err));
        finish_ota_session_state();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandEnd,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     esp_err_to_name(err));
        return;
    }

    err = esp_ota_set_boot_partition(partition);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_ota_set_boot_partition failed: %s", esp_err_to_name(err));
        finish_ota_session_state();
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandEnd,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     esp_err_to_name(err));
        return;
    }

    ESP_LOGI(kTag, "H2 OTA complete: %lu bytes, next boot partition=%s",
             static_cast<unsigned long>(g_ota.written),
             partition->label);
    finish_ota_session_state();
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandEnd,
                 zigbee_mirror::ota_protocol::kResultOk,
                 end.image_size,
                 "complete");
    schedule_h2_restart("OTA update");
}

void handle_ota_abort(const zigbee_mirror::Frame &frame)
{
    const uint32_t written = g_ota.written;
    abort_ota_session();
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandAbort,
                 zigbee_mirror::ota_protocol::kResultOk,
                 written,
                 "aborted");
}

void handle_info_request(const zigbee_mirror::Frame &frame)
{
    ++g_uart_info_requests;
#if ZM_H2_UART_VERBOSE_LOGS
    ESP_LOGI(kTag, "UART info request from P4: seq=%u", frame.sequence);
#endif

    const zigbee_mirror::ota_protocol::InfoPayload info = make_runtime_info_payload();

    const esp_err_t err = send_uart_frame(zigbee_mirror::FrameType::Status,
                                          frame.sequence,
                                          zigbee_mirror::ota_protocol::make_info_response_payload(info));
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to send H2 info response: %s", esp_err_to_name(err));
    }
#if ZM_H2_UART_VERBOSE_LOGS
    else {
        ESP_LOGI(kTag, "UART info response sent to P4: seq=%u", frame.sequence);
    }
#endif
}

void handle_endpoint_config_frame(const zigbee_mirror::Frame &frame)
{
    zigbee_mirror::EndpointConfigPayload parsed;
    std::string error;
    if (!zigbee_mirror::parse_endpoint_config_payload(frame.payload, &parsed, &error)) {
        ++g_endpoint_config_errors;
        ESP_LOGW(kTag,
                 "endpoint config rejected: seq=%u payload=%u error=%s",
                 frame.sequence,
                 static_cast<unsigned>(frame.payload.size()),
                 error.c_str());
        send_status(frame.sequence, zigbee_mirror::StatusCode::Error, error.c_str());
        return;
    }

    size_t planned_count = 0;
    size_t pending_count = 0;
    for (const zigbee_mirror::Mapping &mapping : parsed.mappings) {
        zigbee_mirror::ZigbeeEndpointPlan plan;
        if (zigbee_mirror::make_zigbee_endpoint_plan(mapping, &plan, &error)) {
            ++planned_count;
            ESP_LOGI(kTag, "endpoint plan accepted: %s",
                     zigbee_mirror::describe_zigbee_endpoint_plan(plan).c_str());
        } else {
            ++pending_count;
            ESP_LOGW(kTag,
                     "endpoint plan pending: endpoint=%u domain=%s entity=%s reason=%s",
                     static_cast<unsigned>(mapping.endpoint_id),
                     zigbee_mirror::to_string(mapping.domain),
                     mapping.entity_id.c_str(),
                     error.c_str());
        }
    }

    const std::vector<uint8_t> incoming_payload = zigbee_mirror::make_endpoint_config_payload(parsed.mappings);
    std::vector<uint8_t> persisted_payload;
    esp_err_t persisted_err = read_endpoint_config_payload_from_nvs(&persisted_payload);
    const bool config_changed = persisted_err != ESP_OK || incoming_payload != persisted_payload;
    if (persisted_err != ESP_OK && persisted_err != ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(kTag,
                 "endpoint config change check could not read persisted payload: %s",
                 esp_err_to_name(persisted_err));
    }

    const size_t applied_count = parsed.mappings.size();
    const bool zigbee_already_started = g_zigbee_started;
    const esp_err_t persist_err = save_endpoint_config_payload_to_nvs(parsed.mappings);
    if (persist_err != ESP_OK) {
        ESP_LOGW(kTag, "endpoint config persistence failed: %s", esp_err_to_name(persist_err));
    }
    if (!apply_endpoint_config_snapshot(std::move(parsed.mappings), false)) {
        send_status(frame.sequence, zigbee_mirror::StatusCode::Error, "config lock timeout");
        return;
    }
    if (zigbee_already_started && config_changed) {
        g_zigbee_restart_required = true;
    }

    char message[128] = {};
    std::snprintf(message,
                  sizeof(message),
                  g_zigbee_restart_required
                      ? "accepted %u mappings, %u planned, %u pending; restart H2 to rebuild Zigbee endpoints"
                      : (zigbee_already_started
                             ? "accepted %u mappings, %u planned, %u pending; endpoint config unchanged"
                             : "applied %u mappings, %u planned, %u pending"),
                  static_cast<unsigned>(applied_count),
                  static_cast<unsigned>(planned_count),
                  static_cast<unsigned>(pending_count));
    ESP_LOGI(kTag,
             "endpoint config applied: seq=%u revision=%lu %s",
             frame.sequence,
             static_cast<unsigned long>(g_endpoint_config_revision),
             message);
    send_status(frame.sequence, zigbee_mirror::StatusCode::EndpointConfigApplied, message);
}

void h2_debug_heartbeat_task(void *arg)
{
    (void)arg;

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(ZM_H2_DEBUG_HEARTBEAT_MS));

        const zigbee_mirror::ota_protocol::InfoPayload info = make_runtime_info_payload();
        ESP_LOGI(kTag,
                 "debug heartbeat: usb=%s uptime=%lums fw=%s version=%s build=%s uart%d tx=GPIO%d rx=GPIO%d baud=%d ota_active=%s ota=%lu/%lu endpoints=%u endpoint_rev=%lu endpoint_errors=%lu zigbee_role=%s zigbee_started=%s zigbee_joined=%s zigbee_routing=%s zigbee_active_endpoints=%u p4_reports=%lu/%lu/%lu zigbee_reports=%lu/%lu",
                 usb_serial_jtag_is_connected() ? "connected" : "disconnected",
                 static_cast<unsigned long>(info.uptime_ms),
                 info.firmware_name.c_str(),
                 info.firmware_version.c_str(),
                 info.build_timestamp.c_str(),
                 ZM_H2_UART_PORT,
                 ZM_H2_UART_TX_GPIO,
                 ZM_H2_UART_RX_GPIO,
                 ZM_H2_UART_BAUD,
                 info.ota_active ? "true" : "false",
                 static_cast<unsigned long>(info.ota_written),
                 static_cast<unsigned long>(info.ota_expected_size),
                 static_cast<unsigned>(info.endpoint_count),
                 static_cast<unsigned long>(info.endpoint_config_revision),
                 static_cast<unsigned long>(g_endpoint_config_errors),
                 info.zigbee_role.c_str(),
                 info.zigbee_started ? "true" : "false",
                 info.zigbee_joined ? "true" : "false",
                 info.zigbee_routing_enabled ? "true" : "false",
                 static_cast<unsigned>(info.zigbee_active_endpoints.size()),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_received),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_applied),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_failed),
                 static_cast<unsigned long>(g_zigbee_onoff_reports_sent),
                 static_cast<unsigned long>(g_zigbee_onoff_reports_failed));
#if ZM_H2_UART_VERBOSE_LOGS
        ESP_LOGI(kTag,
                 "debug uart stats: rx_bytes=%lu frames=%lu info_requests=%lu invalid_frames=%lu",
                 static_cast<unsigned long>(g_uart_rx_bytes),
                 static_cast<unsigned long>(g_uart_rx_frames),
                 static_cast<unsigned long>(g_uart_info_requests),
                 static_cast<unsigned long>(g_uart_rx_invalid_frames));
#endif
    }
}

void start_debug_heartbeat()
{
    if (xTaskCreate(h2_debug_heartbeat_task,
                    "h2_debug",
                    ZM_H2_DEBUG_TASK_STACK_SIZE,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to start H2 debug heartbeat task");
    }
}

#if ZM_HAS_ESP_ZIGBEE
void clear_zigbee_pairing_state(bool cancel_timeout_alarm);
void schedule_zigbee_pairing(uint16_t window_seconds);
void zigbee_start_commissioning_cb(uint8_t mode_mask);
void zigbee_pairing_timeout_cb(uint8_t param);
void zigbee_start_active_scan_cb(uint8_t param);
void zigbee_active_scan_timeout_cb(uint8_t generation);
void zigbee_local_reset_cb(uint8_t param);
void zigbee_manual_reconnect_cb(uint8_t param);
void zigbee_factory_reset_cb(uint8_t param);
#endif

#if ZM_HAS_ESP_ZIGBEE
uint32_t normalize_zigbee_scan_channel_mask(uint32_t channel_mask)
{
    const uint32_t normalized = channel_mask & ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK;
    return normalized != 0 ? normalized : ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK;
}

uint8_t normalize_zigbee_scan_duration(uint8_t duration)
{
    if (duration == 0) {
        return kZigbeeDiagnosticScanDuration;
    }
    return std::clamp<uint8_t>(duration, 1, 8);
}

uint8_t zigbee_scan_channel_count(uint32_t channel_mask)
{
    uint8_t count = 0;
    const uint32_t normalized = normalize_zigbee_scan_channel_mask(channel_mask);
    for (uint8_t channel = 11; channel <= 26; ++channel) {
        if ((normalized & (1UL << channel)) != 0) {
            ++count;
        }
    }
    return count == 0 ? 16 : count;
}

uint32_t zigbee_scan_timeout_ms(uint32_t channel_mask, uint8_t duration)
{
    const uint32_t channels = zigbee_scan_channel_count(channel_mask);
    const uint32_t per_channel_ms = ((1UL << normalize_zigbee_scan_duration(duration)) + 1UL) * 16UL;
    return channels * per_channel_ms + kZigbeeScanTimeoutMarginMs;
}

void zigbee_active_scan_timeout_cb(uint8_t generation)
{
    const uint32_t now_ms = static_cast<uint32_t>(runtime_uptime_ms());
    bool timed_out = false;

    if (g_zigbee_scan_lock != nullptr &&
        xSemaphoreTake(g_zigbee_scan_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
        if (g_zigbee_scan_active && g_zigbee_scan_generation == generation) {
            g_zigbee_scan_active = false;
            g_zigbee_scan_completed_ms = now_ms;
            g_zigbee_scan_status = static_cast<uint32_t>(ESP_ERR_TIMEOUT);
            std::snprintf(g_zigbee_scan_status_name,
                          sizeof(g_zigbee_scan_status_name),
                          "%s",
                          "TIMEOUT");
            g_zigbee_scan_networks.clear();
            set_zigbee_scan_last_event_locked("Zigbee active scan timed out waiting for SDK callback");
            timed_out = true;
        }
        xSemaphoreGive(g_zigbee_scan_lock);
    }

    if (timed_out) {
        ESP_LOGW(kTag, "Zigbee active scan timed out waiting for SDK callback");
    }
}

void zigbee_active_scan_complete_cb(esp_zb_zdp_status_t status,
                                    uint8_t count,
                                    esp_zb_network_descriptor_t *descriptors)
{
    const uint32_t now_ms = static_cast<uint32_t>(runtime_uptime_ms());
    const char *status_name = zigbee_zdp_status_name(status);
    uint8_t copied = 0;

    if (g_zigbee_scan_lock != nullptr &&
        xSemaphoreTake(g_zigbee_scan_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
        g_zigbee_scan_active = false;
        g_zigbee_scan_completed_ms = now_ms;
        g_zigbee_scan_status = static_cast<uint32_t>(status);
        std::snprintf(g_zigbee_scan_status_name,
                      sizeof(g_zigbee_scan_status_name),
                      "%s",
                      status_name);
        g_zigbee_scan_networks.clear();

        const uint8_t limit = std::min<uint8_t>(count, static_cast<uint8_t>(kZigbeeScanMaxNetworks));
        for (uint8_t i = 0; i < limit && descriptors != nullptr; ++i) {
            zigbee_mirror::ota_protocol::ZigbeeScanNetwork network;
            network.pan_id = descriptors[i].short_pan_id;
            std::copy(descriptors[i].extended_pan_id,
                      descriptors[i].extended_pan_id + network.extended_pan_id.size(),
                      network.extended_pan_id.begin());
            network.channel = descriptors[i].logic_channel;
            network.permit_joining = descriptors[i].permit_joining;
            network.router_capacity = descriptors[i].router_capacity;
            network.end_device_capacity = descriptors[i].end_device_capacity;
            g_zigbee_scan_networks.push_back(network);
            ++copied;
        }

        char event[160] = {};
        std::snprintf(event,
                      sizeof(event),
                      "Zigbee active scan complete: status=%s networks=%u stored=%u",
                      status_name,
                      static_cast<unsigned>(count),
                      static_cast<unsigned>(copied));
        set_zigbee_scan_last_event_locked(event);
        xSemaphoreGive(g_zigbee_scan_lock);
    }

    esp_zb_scheduler_alarm_cancel(reinterpret_cast<esp_zb_callback_t>(zigbee_active_scan_timeout_cb),
                                  g_zigbee_scan_generation);

    ESP_LOGI(kTag,
             "Zigbee active scan complete: status=%s networks=%u stored=%u",
             status_name,
             static_cast<unsigned>(count),
             static_cast<unsigned>(copied));

    for (uint8_t i = 0; i < copied && descriptors != nullptr; ++i) {
        ESP_LOGI(kTag,
                 "Zigbee active scan network: ch=%u pan=0x%04hx permit=%s router_capacity=%s end_device_capacity=%s ext_pan=%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x",
                 static_cast<unsigned>(descriptors[i].logic_channel),
                 descriptors[i].short_pan_id,
                 descriptors[i].permit_joining ? "true" : "false",
                 descriptors[i].router_capacity ? "true" : "false",
                 descriptors[i].end_device_capacity ? "true" : "false",
                 descriptors[i].extended_pan_id[7],
                 descriptors[i].extended_pan_id[6],
                 descriptors[i].extended_pan_id[5],
                 descriptors[i].extended_pan_id[4],
                 descriptors[i].extended_pan_id[3],
                 descriptors[i].extended_pan_id[2],
                 descriptors[i].extended_pan_id[1],
                 descriptors[i].extended_pan_id[0]);
    }
}

void zigbee_start_active_scan_cb(uint8_t param)
{
    (void)param;

    uint32_t channel_mask = ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK;
    uint8_t duration = kZigbeeDiagnosticScanDuration;
    if (g_zigbee_scan_lock != nullptr &&
        xSemaphoreTake(g_zigbee_scan_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
        channel_mask = g_zigbee_scan_channel_mask;
        duration = g_zigbee_scan_duration;
        xSemaphoreGive(g_zigbee_scan_lock);
    }

    ESP_LOGI(kTag,
             "Zigbee active scan started: channel_mask=0x%08lx duration=%u",
             static_cast<unsigned long>(channel_mask),
             static_cast<unsigned>(duration));
    esp_zb_zdo_active_scan_request(channel_mask, duration, zigbee_active_scan_complete_cb);
}

void zigbee_local_reset_cb(uint8_t param)
{
    (void)param;
    esp_zb_bdb_reset_via_local_action();
}

void zigbee_manual_reconnect_cb(uint8_t param)
{
    (void)param;
    update_zigbee_network_snapshot();
    request_zigbee_device_announcement("manual reconnect");
}

void zigbee_factory_reset_cb(uint8_t param)
{
    (void)param;
    ESP_LOGW(kTag, "Zigbee factory reset requested after coordinator leave without rejoin");
    esp_zb_factory_reset();
}
#endif

void handle_zigbee_pair_command(const zigbee_mirror::Frame &frame)
{
    if (frame.payload.size() != 1 && frame.payload.size() != 3) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeePair,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "bad zigbee pair payload");
        return;
    }

#if ZM_HAS_ESP_ZIGBEE
    uint16_t requested_window_s = zigbee_mirror::ota_protocol::kZigbeePairDefaultWindowSeconds;
    if (frame.payload.size() == 3) {
        requested_window_s = static_cast<uint16_t>(frame.payload[1]) |
                             static_cast<uint16_t>(static_cast<uint16_t>(frame.payload[2]) << 8);
    }
    const uint16_t pairing_window_s = normalize_zigbee_pairing_window(requested_window_s);

    if (g_zigbee_joined) {
        set_zigbee_last_event("Zigbee pairing request ignored; already joined");
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeePair,
                     zigbee_mirror::ota_protocol::kResultOk,
                     0,
                     "already joined");
        return;
    }

    if (g_zigbee_restart_required) {
        set_zigbee_last_event("Zigbee pairing request rejected; restart required");
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeePair,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "Restart H2 to rebuild Zigbee endpoints before pairing");
        return;
    }

    if (!g_zigbee_started) {
        set_zigbee_last_event("Zigbee pairing request rejected; stack is not started");
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeePair,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "Zigbee stack is not started; configure a switch mapping first");
        return;
    }

    if (g_zigbee_pairing_active) {
        const std::string message = "pairing already active; " +
                                    std::to_string(zigbee_pairing_remaining_seconds()) +
                                    "s remaining";
        set_zigbee_last_event(message.c_str());
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeePair,
                     zigbee_mirror::ota_protocol::kResultOk,
                     0,
                     message.c_str());
        return;
    }

    schedule_zigbee_pairing(pairing_window_s);
    const std::string message = g_zigbee_stack_ready
                                    ? "pairing started for " + std::to_string(pairing_window_s) + "s"
                                    : "pairing queued for " + std::to_string(pairing_window_s) +
                                          "s until Zigbee stack is ready";
    set_zigbee_last_event(message.c_str());
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandZigbeePair,
                 zigbee_mirror::ota_protocol::kResultOk,
                 0,
                 message.c_str());
#else
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandZigbeePair,
                 zigbee_mirror::ota_protocol::kResultError,
                 0,
                 "Zigbee SDK is not available in this build");
#endif
}

void handle_zigbee_scan_command(const zigbee_mirror::Frame &frame)
{
    if (frame.payload.size() != 1 && frame.payload.size() != 6) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeScan,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "bad zigbee scan payload");
        return;
    }

#if ZM_HAS_ESP_ZIGBEE
    if (!g_zigbee_started || !g_zigbee_stack_ready) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeScan,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "Zigbee stack is not ready");
        return;
    }

    if (g_zigbee_pairing_requested || g_zigbee_pairing_active) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeScan,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "Zigbee pairing is active");
        return;
    }

    uint32_t channel_mask = ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK;
    uint8_t duration = kZigbeeDiagnosticScanDuration;
    if (frame.payload.size() == 6) {
        channel_mask = static_cast<uint32_t>(frame.payload[1]) |
                       (static_cast<uint32_t>(frame.payload[2]) << 8) |
                       (static_cast<uint32_t>(frame.payload[3]) << 16) |
                       (static_cast<uint32_t>(frame.payload[4]) << 24);
        duration = frame.payload[5];
    }
    channel_mask = normalize_zigbee_scan_channel_mask(channel_mask);
    duration = normalize_zigbee_scan_duration(duration);

    if (g_zigbee_scan_lock == nullptr ||
        xSemaphoreTake(g_zigbee_scan_lock, pdMS_TO_TICKS(1000)) != pdTRUE) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeScan,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "scan lock timeout");
        return;
    }

    if (g_zigbee_scan_active) {
        xSemaphoreGive(g_zigbee_scan_lock);
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeScan,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "Zigbee active scan already running");
        return;
    }

    g_zigbee_scan_active = true;
    g_zigbee_scan_channel_mask = channel_mask;
    g_zigbee_scan_duration = duration;
    g_zigbee_scan_started_ms = static_cast<uint32_t>(runtime_uptime_ms());
    g_zigbee_scan_completed_ms = 0;
    g_zigbee_scan_status = 0xffffffffUL;
    std::snprintf(g_zigbee_scan_status_name, sizeof(g_zigbee_scan_status_name), "%s", "IN_PROGRESS");
    g_zigbee_scan_networks.clear();
    ++g_zigbee_scan_generation;
    if (g_zigbee_scan_generation == 0) {
        ++g_zigbee_scan_generation;
    }
    const uint8_t scan_generation = g_zigbee_scan_generation;
    set_zigbee_scan_last_event_locked("Zigbee active scan scheduled");
    xSemaphoreGive(g_zigbee_scan_lock);

    esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_start_active_scan_cb), 0, 0);
    esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_active_scan_timeout_cb),
                           scan_generation,
                           zigbee_scan_timeout_ms(channel_mask, duration));
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandZigbeeScan,
                 zigbee_mirror::ota_protocol::kResultOk,
                 0,
                 "Zigbee active scan started");
#else
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandZigbeeScan,
                 zigbee_mirror::ota_protocol::kResultError,
                 0,
                 "Zigbee SDK is not available in this build");
#endif
}

void handle_zigbee_leave_command(const zigbee_mirror::Frame &frame)
{
    if (frame.payload.size() != 1) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeLeave,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "bad zigbee leave payload");
        return;
    }

#if ZM_HAS_ESP_ZIGBEE
    if (!g_zigbee_started || !g_zigbee_stack_ready) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeLeave,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "Zigbee stack is not ready");
        return;
    }

    clear_zigbee_pairing_state(true);

    if (!g_zigbee_joined) {
        g_zigbee_factory_new = esp_zb_bdb_is_factory_new();
        clear_zigbee_network_snapshot();
        set_zigbee_last_event("Zigbee leave request ignored; not joined");
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeLeave,
                     zigbee_mirror::ota_protocol::kResultOk,
                     0,
                     "not joined");
        return;
    }

    g_zigbee_joined = false;
    g_zigbee_factory_new = true;
    clear_zigbee_network_snapshot();
    set_zigbee_last_event("Zigbee local leave/reset requested by P4");
    esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_local_reset_cb), 0, 0);
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandZigbeeLeave,
                 zigbee_mirror::ota_protocol::kResultOk,
                 0,
                 "Zigbee leave/reset requested; pair again to reconnect");
#else
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandZigbeeLeave,
                 zigbee_mirror::ota_protocol::kResultError,
                 0,
                 "Zigbee SDK is not available in this build");
#endif
}

void handle_zigbee_rejoin_command(const zigbee_mirror::Frame &frame)
{
    if (frame.payload.size() != 1 && frame.payload.size() != 3) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeRejoin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "bad zigbee rejoin payload");
        return;
    }

#if ZM_HAS_ESP_ZIGBEE
    uint16_t requested_window_s = zigbee_mirror::ota_protocol::kZigbeePairDefaultWindowSeconds;
    if (frame.payload.size() == 3) {
        requested_window_s = static_cast<uint16_t>(frame.payload[1]) |
                             static_cast<uint16_t>(static_cast<uint16_t>(frame.payload[2]) << 8);
    }
    const uint16_t pairing_window_s = normalize_zigbee_pairing_window(requested_window_s);

    if (g_zigbee_restart_required) {
        set_zigbee_last_event("Zigbee reconnect request rejected; restart required");
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeRejoin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "Restart H2 to rebuild Zigbee endpoints before reconnecting");
        return;
    }

    if (!g_zigbee_started) {
        set_zigbee_last_event("Zigbee reconnect request rejected; stack is not started");
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeRejoin,
                     zigbee_mirror::ota_protocol::kResultError,
                     0,
                     "Zigbee stack is not started; configure a switch mapping first");
        return;
    }

    if (g_zigbee_joined) {
        update_zigbee_network_snapshot();
        esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_manual_reconnect_cb), 0, 0);
        set_zigbee_last_event("Zigbee reconnect requested; device announcement queued");
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeRejoin,
                     zigbee_mirror::ota_protocol::kResultOk,
                     0,
                     "Zigbee reconnect announced on current network");
        return;
    }

    if (g_zigbee_pairing_active) {
        const std::string message = "reconnect already active; " +
                                    std::to_string(zigbee_pairing_remaining_seconds()) +
                                    "s remaining";
        set_zigbee_last_event(message.c_str());
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandZigbeeRejoin,
                     zigbee_mirror::ota_protocol::kResultOk,
                     0,
                     message.c_str());
        return;
    }

    schedule_zigbee_pairing(pairing_window_s);
    const std::string message = g_zigbee_stack_ready
                                    ? "reconnect pairing started for " + std::to_string(pairing_window_s) + "s"
                                    : "reconnect pairing queued for " + std::to_string(pairing_window_s) +
                                          "s until Zigbee stack is ready";
    set_zigbee_last_event(message.c_str());
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandZigbeeRejoin,
                 zigbee_mirror::ota_protocol::kResultOk,
                 0,
                 message.c_str());
#else
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandZigbeeRejoin,
                 zigbee_mirror::ota_protocol::kResultError,
                 0,
                 "Zigbee SDK is not available in this build");
#endif
}

void handle_restart_command(const zigbee_mirror::Frame &frame)
{
    if (frame.payload.size() != 1) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandRestart,
                     zigbee_mirror::ota_protocol::kResultError,
                     g_ota.written,
                     "bad restart payload");
        return;
    }

    if (g_ota.active) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandRestart,
                     zigbee_mirror::ota_protocol::kResultError,
                     g_ota.written,
                     "OTA is active");
        return;
    }

    if (!schedule_h2_restart("P4 UART restart command")) {
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandRestart,
                     zigbee_mirror::ota_protocol::kResultError,
                     g_ota.written,
                     "failed to schedule H2 restart");
        return;
    }

    set_zigbee_last_event("H2 restart requested by P4");
    send_ota_ack(frame.sequence,
                 zigbee_mirror::ota_protocol::kCommandRestart,
                 zigbee_mirror::ota_protocol::kResultOk,
                 g_ota.written,
                 "restarting H2");
}

void handle_control_frame(const zigbee_mirror::Frame &frame)
{
    if (frame.payload.empty()) {
        ESP_LOGW(kTag, "UART control frame from P4 has empty payload: seq=%u", frame.sequence);
        send_ota_ack(frame.sequence, 0, zigbee_mirror::ota_protocol::kResultError, g_ota.written, "empty control payload");
        return;
    }

    const uint8_t command = frame.payload[0];
#if ZM_H2_UART_VERBOSE_LOGS
    ESP_LOGI(kTag,
             "UART control frame from P4: seq=%u command=%s payload=%u bytes",
             frame.sequence,
             zigbee_mirror::ota_protocol::command_name(command),
             static_cast<unsigned>(frame.payload.size()));
#endif
    switch (command) {
    case zigbee_mirror::ota_protocol::kCommandPing:
        send_ota_ack(frame.sequence,
                     zigbee_mirror::ota_protocol::kCommandPing,
                     zigbee_mirror::ota_protocol::kResultOk,
                     g_ota.written,
                     "pong");
        break;
    case zigbee_mirror::ota_protocol::kCommandInfo:
        handle_info_request(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandBegin:
        handle_ota_begin(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandChunk:
        handle_ota_chunk(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandEnd:
        handle_ota_end(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandAbort:
        handle_ota_abort(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandZigbeePair:
        handle_zigbee_pair_command(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandZigbeeScan:
        handle_zigbee_scan_command(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandZigbeeLeave:
        handle_zigbee_leave_command(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandZigbeeRejoin:
        handle_zigbee_rejoin_command(frame);
        break;
    case zigbee_mirror::ota_protocol::kCommandRestart:
        handle_restart_command(frame);
        break;
    default:
        send_ota_ack(frame.sequence, command, zigbee_mirror::ota_protocol::kResultError, g_ota.written, "unknown command");
        break;
    }
}

void handle_state_report_frame(const zigbee_mirror::Frame &frame)
{
    zigbee_mirror::OnOffPayload payload;
    if (!zigbee_mirror::parse_onoff_payload(frame.payload, &payload)) {
        ++g_zigbee_p4_state_reports_failed;
        ESP_LOGW(kTag,
                 "P4 state report ignored: seq=%u unsupported payload=%u bytes reports=%lu/%lu/%lu",
                 frame.sequence,
                 static_cast<unsigned>(frame.payload.size()),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_received),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_applied),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_failed));
        return;
    }

    ++g_zigbee_p4_state_reports_received;
    ESP_LOGI(kTag,
             "P4 state report received: seq=%u endpoint=%u state=%s reports=%lu/%lu/%lu",
             frame.sequence,
             static_cast<unsigned>(payload.endpoint_id),
             payload.on ? "on" : "off",
             static_cast<unsigned long>(g_zigbee_p4_state_reports_received),
             static_cast<unsigned long>(g_zigbee_p4_state_reports_applied),
             static_cast<unsigned long>(g_zigbee_p4_state_reports_failed));

    const esp_err_t err = apply_zigbee_onoff_state_from_p4(payload.endpoint_id, payload.on);
    if (err == ESP_OK) {
        ++g_zigbee_p4_state_reports_applied;
        const esp_err_t confirm_err = send_zigbee_state_applied(frame.sequence,
                                                                payload.endpoint_id,
                                                                payload.on);
        ESP_LOGI(kTag,
                 "P4 state report applied to Zigbee: seq=%u endpoint=%u state=%s confirmation=%s reports=%lu/%lu/%lu",
                 frame.sequence,
                 static_cast<unsigned>(payload.endpoint_id),
                 payload.on ? "on" : "off",
                 esp_err_to_name(confirm_err),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_received),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_applied),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_failed));
    } else {
        ++g_zigbee_p4_state_reports_failed;
        ESP_LOGW(kTag,
                 "P4 state report failed: seq=%u endpoint=%u state=%s err=%s reports=%lu/%lu/%lu",
                 frame.sequence,
                 static_cast<unsigned>(payload.endpoint_id),
                 payload.on ? "on" : "off",
                 esp_err_to_name(err),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_received),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_applied),
                 static_cast<unsigned long>(g_zigbee_p4_state_reports_failed));
    }
}

void h2_uart_task(void *arg)
{
    (void)arg;

    zigbee_mirror::FrameDecoder decoder(kRuntimeMaxPayloadSize);
    zigbee_mirror::Frame frame;
    uint8_t buffer[kUartReadBufferSize] = {};

    while (true) {
        const int read = uart_read_bytes(h2_uart_port(), buffer, sizeof(buffer), pdMS_TO_TICKS(500));
        if (read <= 0) {
            continue;
        }
        g_uart_rx_bytes += static_cast<uint32_t>(read);
#if ZM_H2_UART_VERBOSE_LOGS
        ESP_LOGI(kTag, "UART RX from P4: %d bytes", read);
#endif

        for (int i = 0; i < read; ++i) {
            const zigbee_mirror::DecodeStatus status = decoder.push(buffer[i], &frame);
            if (status == zigbee_mirror::DecodeStatus::FrameReady) {
                ++g_uart_rx_frames;
                if (frame.type == zigbee_mirror::FrameType::Control) {
                    handle_control_frame(frame);
                } else if (frame.type == zigbee_mirror::FrameType::EndpointConfig) {
                    handle_endpoint_config_frame(frame);
                } else if (frame.type == zigbee_mirror::FrameType::StateReport) {
                    handle_state_report_frame(frame);
                } else {
                    ESP_LOGW(kTag,
                             "unexpected UART frame type from P4: type=%u seq=%u payload=%u bytes",
                             static_cast<unsigned>(frame.type),
                             frame.sequence,
                             static_cast<unsigned>(frame.payload.size()));
                }
                continue;
            }

            if (status == zigbee_mirror::DecodeStatus::CrcError ||
                status == zigbee_mirror::DecodeStatus::ProtocolError) {
                ++g_uart_rx_invalid_frames;
                ESP_LOGW(kTag, "discarded invalid UART frame");
            }
        }
    }
}

void send_boot_status()
{
    const std::vector<uint8_t> payload =
        zigbee_mirror::make_status_payload(zigbee_mirror::StatusCode::Booted, "h2 booted");

    const esp_err_t err = send_uart_frame(zigbee_mirror::FrameType::Status, 1, payload);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to send boot status frame: %s", esp_err_to_name(err));
    }
}

void start_runtime_uart_agent()
{
    uart_config_t uart_config = {};
    uart_config.baud_rate = ZM_H2_UART_BAUD;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity = UART_PARITY_DISABLE;
    uart_config.stop_bits = UART_STOP_BITS_1;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_config.source_clk = UART_SCLK_DEFAULT;

    esp_err_t err = uart_param_config(h2_uart_port(), &uart_config);
    if (err == ESP_OK) {
        err = uart_set_pin(h2_uart_port(),
                           ZM_H2_UART_TX_GPIO,
                           ZM_H2_UART_RX_GPIO,
                           UART_PIN_NO_CHANGE,
                           UART_PIN_NO_CHANGE);
    }
    if (err == ESP_OK) {
        err = uart_driver_install(h2_uart_port(),
                                  ZM_H2_UART_RX_BUFFER_SIZE,
                                  ZM_H2_UART_TX_BUFFER_SIZE,
                                  0,
                                  nullptr,
                                  0);
    }

    if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(kTag, "runtime UART driver already installed, keeping existing driver");
        err = ESP_OK;
    }

    ESP_ERROR_CHECK(err);

    ESP_LOGI(kTag,
             "runtime UART OTA agent ready: port=%d tx=GPIO%d rx=GPIO%d baud=%d",
             ZM_H2_UART_PORT,
             ZM_H2_UART_TX_GPIO,
             ZM_H2_UART_RX_GPIO,
             ZM_H2_UART_BAUD);

    send_boot_status();

    if (xTaskCreate(h2_uart_task,
                    "h2_uart",
                    ZM_H2_UART_TASK_STACK_SIZE,
                    nullptr,
                    tskIDLE_PRIORITY + 2,
                    nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to start H2 UART task");
    }

    if (xTaskCreate(h2_state_heartbeat_task,
                    "h2_state",
                    3072,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to start H2 state heartbeat task");
    }
}

void mark_running_app_valid()
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state = ESP_OTA_IMG_UNDEFINED;
    if (running == nullptr || esp_ota_get_state_partition(running, &ota_state) != ESP_OK) {
        return;
    }

    if (ota_state != ESP_OTA_IMG_PENDING_VERIFY) {
        return;
    }

    const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err == ESP_OK) {
        ESP_LOGI(kTag, "marked running OTA app valid");
    } else {
        ESP_LOGW(kTag, "failed to mark running OTA app valid: %s", esp_err_to_name(err));
    }
}

void delayed_app_validation_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(8000));
    mark_running_app_valid();
    vTaskDelete(nullptr);
}

void schedule_running_app_validation()
{
    if (xTaskCreate(delayed_app_validation_task,
                    "app_validate",
                    2048,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to schedule running app validation");
    }
}

#if ZM_HAS_ESP_ZIGBEE
void clear_zigbee_pairing_state(bool cancel_timeout_alarm)
{
    if (cancel_timeout_alarm) {
        esp_zb_scheduler_alarm_cancel(reinterpret_cast<esp_zb_callback_t>(zigbee_pairing_timeout_cb), 0);
    }
    g_zigbee_pairing_requested = false;
    g_zigbee_pairing_active = false;
    g_zigbee_pairing_window_s = 0;
    g_zigbee_pairing_deadline_ms = 0;
}

bool schedule_zigbee_steering_retry_if_active(esp_err_t err, const char *phase, char *event, size_t event_size)
{
    const esp_zb_bdb_commissioning_status_t bdb_status = esp_zb_get_bdb_commissioning_status();
    const uint16_t remaining_s = zigbee_pairing_remaining_seconds();
    const bool retry =
        g_zigbee_pairing_requested &&
        g_zigbee_pairing_active &&
        !g_zigbee_joined &&
        remaining_s > 0;

    std::snprintf(event,
                  event_size,
                  retry
                      ? "Zigbee network steering %s: %s bdb=%s; retrying in %lus (%us remaining)"
                      : "Zigbee network steering %s: %s bdb=%s",
                  phase != nullptr ? phase : "failed",
                  esp_err_to_name(err),
                  zigbee_bdb_status_name(bdb_status),
                  static_cast<unsigned long>(kZigbeeSteeringRetryMs / 1000U),
                  static_cast<unsigned>(remaining_s));

    if (retry) {
        esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_start_commissioning_cb),
                               ESP_ZB_BDB_MODE_NETWORK_STEERING,
                               kZigbeeSteeringRetryMs);
    }

    return retry;
}

void zigbee_start_commissioning_cb(uint8_t mode_mask)
{
    if (mode_mask == ESP_ZB_BDB_MODE_NETWORK_STEERING) {
        g_zigbee_pairing_active = true;
    }
    const esp_err_t err = esp_zb_bdb_start_top_level_commissioning(mode_mask);
    if (err != ESP_OK) {
        if (mode_mask == ESP_ZB_BDB_MODE_NETWORK_STEERING) {
            char event[160] = {};
            const bool retry = schedule_zigbee_steering_retry_if_active(err, "failed to start", event, sizeof(event));
            std::snprintf(g_zigbee_last_status_name,
                          sizeof(g_zigbee_last_status_name),
                          "%s",
                          esp_err_to_name(err));
            g_zigbee_last_status = static_cast<uint32_t>(err);
            set_zigbee_last_event(event);
            if (!retry) {
                clear_zigbee_pairing_state(true);
            }
        }
        ESP_LOGW(kTag, "failed to start Zigbee commissioning mode=0x%x: %s",
                 static_cast<unsigned>(mode_mask),
                 esp_err_to_name(err));
    }
}

void zigbee_pairing_timeout_cb(uint8_t param)
{
    (void)param;

    if (!g_zigbee_pairing_active || g_zigbee_joined) {
        return;
    }

    const uint16_t remaining_s = zigbee_pairing_remaining_seconds();
    if (remaining_s > 0) {
        esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_pairing_timeout_cb),
                               0,
                               static_cast<uint32_t>(remaining_s) * 1000U);
        return;
    }

    const uint16_t window_s = g_zigbee_pairing_window_s;
    clear_zigbee_pairing_state(false);
    const esp_err_t err = esp_zb_bdb_cancel_steering();
    if (err == ESP_OK) {
        set_zigbee_last_event("Zigbee pairing window expired; steering cancel scheduled");
        ESP_LOGI(kTag, "Zigbee pairing window expired after %us; steering cancel scheduled",
                 static_cast<unsigned>(window_s));
    } else {
        std::snprintf(g_zigbee_last_status_name,
                      sizeof(g_zigbee_last_status_name),
                      "%s",
                      esp_err_to_name(err));
        g_zigbee_last_status = static_cast<uint32_t>(err);
        set_zigbee_last_event("Zigbee pairing window expired; steering cancel failed");
        ESP_LOGW(kTag, "Zigbee pairing window expired but steering cancel failed: %s",
                 esp_err_to_name(err));
    }
}

void schedule_zigbee_pairing(uint16_t window_seconds)
{
    const uint16_t normalized_window_s = normalize_zigbee_pairing_window(window_seconds);
    g_zigbee_pairing_requested = true;
    g_zigbee_pairing_window_s = normalized_window_s;
    if (!g_zigbee_started || !g_zigbee_stack_ready) {
        set_zigbee_last_event("Zigbee pairing armed; stack is not ready yet");
        ESP_LOGI(kTag, "Zigbee pairing armed; stack is not ready yet");
        return;
    }

    if (g_zigbee_joined) {
        set_zigbee_last_event("Zigbee pairing request ignored; already joined");
        ESP_LOGI(kTag, "Zigbee pairing request ignored; already joined");
        clear_zigbee_pairing_state(true);
        return;
    }

    if (g_zigbee_restart_required) {
        set_zigbee_last_event("Zigbee pairing request rejected; restart required");
        ESP_LOGW(kTag, "Zigbee pairing request rejected; restart required");
        clear_zigbee_pairing_state(true);
        return;
    }

    g_zigbee_pairing_active = true;
    g_zigbee_pairing_deadline_ms = runtime_uptime_ms() + static_cast<uint64_t>(normalized_window_s) * 1000ULL;
    esp_zb_scheduler_alarm_cancel(reinterpret_cast<esp_zb_callback_t>(zigbee_pairing_timeout_cb), 0);
    ESP_LOGI(kTag,
             "Zigbee network steering scheduled by P4 request for %us",
             static_cast<unsigned>(normalized_window_s));
    set_zigbee_last_event("Zigbee network steering scheduled by P4 request");
    esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_start_commissioning_cb),
                           ESP_ZB_BDB_MODE_NETWORK_STEERING,
                           0);
    esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_pairing_timeout_cb),
                           0,
                           static_cast<uint32_t>(normalized_window_s) * 1000U);
}

void start_armed_zigbee_pairing_if_needed()
{
    if (!g_zigbee_pairing_requested || g_zigbee_joined) {
        return;
    }

    schedule_zigbee_pairing(g_zigbee_pairing_window_s);
}

esp_zb_cfg_t zigbee_router_config()
{
    esp_zb_cfg_t config = {};
    config.esp_zb_role = ESP_ZB_DEVICE_TYPE_ROUTER;
    config.install_code_policy = kZigbeeInstallCodePolicy;
    config.nwk_cfg.zczr_cfg.max_children = kZigbeeRouterMaxChildren;
    return config;
}

esp_err_t add_basic_manufacturer_info(esp_zb_ep_list_t *ep_list, uint8_t endpoint_id)
{
    esp_zb_cluster_list_t *cluster_list = esp_zb_ep_list_get_ep(ep_list, endpoint_id);
    if (cluster_list == nullptr) {
        return ESP_ERR_NOT_FOUND;
    }

    esp_zb_attribute_list_t *basic_cluster = esp_zb_cluster_list_get_cluster(cluster_list,
                                                                            ESP_ZB_ZCL_CLUSTER_ID_BASIC,
                                                                            ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    if (basic_cluster == nullptr) {
        return ESP_ERR_NOT_FOUND;
    }

    esp_err_t err = esp_zb_basic_cluster_add_attr(basic_cluster,
                                                  ESP_ZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID,
                                                  const_cast<char *>(kZigbeeManufacturerName));
    if (err == ESP_OK) {
        err = esp_zb_basic_cluster_add_attr(basic_cluster,
                                            ESP_ZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID,
                                            const_cast<char *>(kZigbeeModelIdentifier));
    }
    return err;
}

esp_err_t add_mains_power_outlet_endpoint(esp_zb_ep_list_t *ep_list,
                                          esp_zb_mains_power_outlet_cfg_t *outlet_config,
                                          uint8_t endpoint_id)
{
    esp_zb_cluster_list_t *cluster_list = esp_zb_mains_power_outlet_clusters_create(outlet_config);
    if (cluster_list == nullptr) {
        return ESP_ERR_NO_MEM;
    }

    esp_zb_endpoint_config_t endpoint_config = {};
    endpoint_config.endpoint = endpoint_id;
    endpoint_config.app_profile_id = ESP_ZB_AF_HA_PROFILE_ID;
    endpoint_config.app_device_id = ESP_ZB_HA_MAINS_POWER_OUTLET_DEVICE_ID;
    endpoint_config.app_device_version = 0;
    return esp_zb_ep_list_add_ep(ep_list, cluster_list, endpoint_config);
}

esp_err_t add_on_off_light_endpoint(esp_zb_ep_list_t *ep_list,
                                    esp_zb_on_off_light_cfg_t *light_config,
                                    uint8_t endpoint_id)
{
    esp_zb_cluster_list_t *cluster_list = esp_zb_on_off_light_clusters_create(light_config);
    if (cluster_list == nullptr) {
        return ESP_ERR_NO_MEM;
    }

    esp_zb_endpoint_config_t endpoint_config = {};
    endpoint_config.endpoint = endpoint_id;
    endpoint_config.app_profile_id = ESP_ZB_AF_HA_PROFILE_ID;
    endpoint_config.app_device_id = ESP_ZB_HA_ON_OFF_LIGHT_DEVICE_ID;
    endpoint_config.app_device_version = 0;
    return esp_zb_ep_list_add_ep(ep_list, cluster_list, endpoint_config);
}

esp_zb_zcl_attr_location_info_t zigbee_onoff_attr_location(uint8_t endpoint_id)
{
    esp_zb_zcl_attr_location_info_t attr_info = {};
    attr_info.endpoint_id = endpoint_id;
    attr_info.cluster_id = ESP_ZB_ZCL_CLUSTER_ID_ON_OFF;
    attr_info.cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE;
    attr_info.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;
    attr_info.attr_id = ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID;
    return attr_info;
}

struct ZigbeeReportDestination {
    uint16_t short_addr = kZigbeeCoordinatorShortAddress;
    uint8_t endpoint = kZigbeeCoordinatorEndpoint;
    uint16_t profile_id = 0;
    uint16_t min_interval = 0;
    uint16_t max_interval = 0;
    uint8_t flags = 0;
    const char *source = "fallback";
};

bool reporting_destination_is_valid(const esp_zb_zcl_reporting_info_t *reporting)
{
    return reporting != nullptr &&
           reporting->direction == ESP_ZB_ZCL_REPORT_DIRECTION_SEND &&
           reporting->ep != 0 &&
           reporting->cluster_id == ESP_ZB_ZCL_CLUSTER_ID_ON_OFF &&
           reporting->cluster_role == ESP_ZB_ZCL_CLUSTER_SERVER_ROLE &&
           reporting->attr_id == ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID &&
           reporting->dst.endpoint != 0 &&
           reporting->dst.short_addr != kZigbeeInvalidShortAddress;
}

ZigbeeReportDestination onoff_report_destination(uint8_t endpoint_id)
{
    const esp_zb_zcl_attr_location_info_t attr_info = zigbee_onoff_attr_location(endpoint_id);
    esp_zb_zcl_reporting_info_t *reporting = esp_zb_zcl_find_reporting_info(attr_info);
    if (!reporting_destination_is_valid(reporting)) {
        if (reporting == nullptr) {
            ESP_LOGI(kTag,
                     "Zigbee OnOff reporting config missing: endpoint=%u; using fallback dst=0x%04x/%u",
                     static_cast<unsigned>(endpoint_id),
                     static_cast<unsigned>(kZigbeeCoordinatorShortAddress),
                     static_cast<unsigned>(kZigbeeCoordinatorEndpoint));
        } else {
            ESP_LOGW(kTag,
                     "Zigbee OnOff reporting config invalid: endpoint=%u dir=%u ep=%u cluster=0x%04x role=%u attr=0x%04x dst=0x%04x/%u flags=0x%02x; using fallback dst=0x%04x/%u",
                     static_cast<unsigned>(endpoint_id),
                     static_cast<unsigned>(reporting->direction),
                     static_cast<unsigned>(reporting->ep),
                     static_cast<unsigned>(reporting->cluster_id),
                     static_cast<unsigned>(reporting->cluster_role),
                     static_cast<unsigned>(reporting->attr_id),
                     static_cast<unsigned>(reporting->dst.short_addr),
                     static_cast<unsigned>(reporting->dst.endpoint),
                     static_cast<unsigned>(reporting->flags),
                     static_cast<unsigned>(kZigbeeCoordinatorShortAddress),
                     static_cast<unsigned>(kZigbeeCoordinatorEndpoint));
        }
        return {};
    }

    ZigbeeReportDestination destination;
    destination.short_addr = reporting->dst.short_addr;
    destination.endpoint = reporting->dst.endpoint;
    destination.profile_id = reporting->dst.profile_id;
    destination.min_interval = reporting->u.send_info.min_interval;
    destination.max_interval = reporting->u.send_info.max_interval;
    destination.flags = reporting->flags;
    destination.source = "reporting";
    return destination;
}

esp_err_t send_zigbee_onoff_report(uint8_t endpoint_id, bool on, const ZigbeeReportDestination &destination)
{
    esp_zb_zcl_report_attr_cmd_t report_cmd = {};
    report_cmd.zcl_basic_cmd.dst_addr_u.addr_short = destination.short_addr;
    report_cmd.zcl_basic_cmd.dst_endpoint = destination.endpoint;
    report_cmd.zcl_basic_cmd.src_endpoint = endpoint_id;
    report_cmd.address_mode = ESP_ZB_APS_ADDR_MODE_16_ENDP_PRESENT;
    report_cmd.clusterID = ESP_ZB_ZCL_CLUSTER_ID_ON_OFF;
    report_cmd.manuf_specific = 0;
    report_cmd.direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_CLI;
    report_cmd.dis_default_resp = 1;
    report_cmd.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;
    report_cmd.attributeID = ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID;

    const esp_err_t err = esp_zb_zcl_report_attr_cmd_req(&report_cmd);
    if (err == ESP_OK) {
        ++g_zigbee_onoff_reports_sent;
        ESP_LOGI(kTag,
                 "Zigbee OnOff report sent: endpoint=%u state=%s dst=0x%04x/%u source=%s profile=0x%04x interval=%u/%u flags=0x%02x reports=%lu/%lu",
                 static_cast<unsigned>(endpoint_id),
                 on ? "on" : "off",
                 static_cast<unsigned>(destination.short_addr),
                 static_cast<unsigned>(destination.endpoint),
                 destination.source,
                 static_cast<unsigned>(destination.profile_id),
                 static_cast<unsigned>(destination.min_interval),
                 static_cast<unsigned>(destination.max_interval),
                 static_cast<unsigned>(destination.flags),
                 static_cast<unsigned long>(g_zigbee_onoff_reports_sent),
                 static_cast<unsigned long>(g_zigbee_onoff_reports_failed));
    } else {
        ++g_zigbee_onoff_reports_failed;
        ESP_LOGW(kTag,
                 "failed to send Zigbee OnOff report: endpoint=%u state=%s dst=0x%04x/%u source=%s err=%s reports=%lu/%lu",
                 static_cast<unsigned>(endpoint_id),
                 on ? "on" : "off",
                 static_cast<unsigned>(destination.short_addr),
                 static_cast<unsigned>(destination.endpoint),
                 destination.source,
                 esp_err_to_name(err),
                 static_cast<unsigned long>(g_zigbee_onoff_reports_sent),
                 static_cast<unsigned long>(g_zigbee_onoff_reports_failed));
    }
    return err;
}

esp_err_t report_zigbee_onoff_state(uint8_t endpoint_id, bool on)
{
    if (!g_zigbee_joined) {
        ++g_zigbee_onoff_reports_failed;
        ESP_LOGW(kTag,
                 "Zigbee OnOff report skipped before join: endpoint=%u state=%s started=%s joined=%s reports=%lu/%lu",
                 static_cast<unsigned>(endpoint_id),
                 on ? "on" : "off",
                 g_zigbee_started ? "true" : "false",
                 g_zigbee_joined ? "true" : "false",
                 static_cast<unsigned long>(g_zigbee_onoff_reports_sent),
                 static_cast<unsigned long>(g_zigbee_onoff_reports_failed));
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(kTag,
             "Zigbee OnOff report requested: endpoint=%u state=%s",
             static_cast<unsigned>(endpoint_id),
             on ? "on" : "off");
    const ZigbeeReportDestination destination = onoff_report_destination(endpoint_id);
    return send_zigbee_onoff_report(endpoint_id, on, destination);
}

esp_err_t apply_zigbee_onoff_state_from_p4(uint8_t endpoint_id, bool on)
{
    if (!g_zigbee_started || !zigbee_endpoint_is_active(endpoint_id)) {
        ESP_LOGW(kTag,
                 "P4 OnOff state cannot be applied: endpoint=%u state=%s started=%s joined=%s active_endpoint=%u active_endpoint_count=%u",
                 static_cast<unsigned>(endpoint_id),
                 on ? "on" : "off",
                 g_zigbee_started ? "true" : "false",
                 g_zigbee_joined ? "true" : "false",
                 static_cast<unsigned>(g_zigbee_endpoint_id),
                 static_cast<unsigned>(g_zigbee_active_endpoint_count));
        return ESP_ERR_INVALID_STATE;
    }

    if (!esp_zb_lock_acquire(pdMS_TO_TICKS(1000))) {
        ESP_LOGW(kTag,
                 "P4 OnOff state cannot be applied: endpoint=%u state=%s Zigbee lock timeout",
                 static_cast<unsigned>(endpoint_id),
                 on ? "on" : "off");
        return ESP_ERR_TIMEOUT;
    }

    ESP_LOGI(kTag,
             "Applying P4 OnOff state to Zigbee attribute: endpoint=%u state=%s joined=%s",
             static_cast<unsigned>(endpoint_id),
             on ? "on" : "off",
             g_zigbee_joined ? "true" : "false");
    g_zigbee_applying_p4_state = true;
    g_zigbee_applying_p4_state_endpoint = endpoint_id;
    bool value = on;
    const esp_zb_zcl_status_t status =
        esp_zb_zcl_set_attribute_val(endpoint_id,
                                     ESP_ZB_ZCL_CLUSTER_ID_ON_OFF,
                                     ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
                                     ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID,
                                     &value,
                                     false);
    g_zigbee_applying_p4_state = false;
    g_zigbee_applying_p4_state_endpoint = 0;

    esp_err_t err = ESP_OK;
    if (status != ESP_ZB_ZCL_STATUS_SUCCESS) {
        ESP_LOGW(kTag,
                 "failed to update Zigbee OnOff attribute from P4: endpoint=%u state=%s zcl_status=0x%02x",
                 static_cast<unsigned>(endpoint_id),
                 on ? "on" : "off",
                 static_cast<unsigned>(status));
        err = ESP_FAIL;
    } else {
        ESP_LOGI(kTag,
                 "Zigbee OnOff attribute updated from P4: endpoint=%u state=%s",
                 static_cast<unsigned>(endpoint_id),
                 on ? "on" : "off");
        remember_zigbee_onoff_state(endpoint_id, on);
        const esp_err_t report_err = report_zigbee_onoff_state(endpoint_id, on);
        if (report_err != ESP_OK) {
            ESP_LOGW(kTag,
                     "Zigbee OnOff attribute applied but coordinator report failed: endpoint=%u state=%s err=%s",
                     static_cast<unsigned>(endpoint_id),
                     on ? "on" : "off",
                     esp_err_to_name(report_err));
        }
    }

    esp_zb_lock_release();
    return err;
}

esp_err_t zigbee_attribute_handler(const esp_zb_zcl_set_attr_value_message_t *message)
{
    if (message == nullptr) {
        return ESP_FAIL;
    }
    if (message->info.status != ESP_ZB_ZCL_STATUS_SUCCESS) {
        ESP_LOGW(kTag, "Zigbee set attribute failed status=%u", static_cast<unsigned>(message->info.status));
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(kTag,
             "Zigbee attribute write: endpoint=%u cluster=0x%04x attr=0x%04x size=%u",
             static_cast<unsigned>(message->info.dst_endpoint),
             static_cast<unsigned>(message->info.cluster),
             static_cast<unsigned>(message->attribute.id),
             static_cast<unsigned>(message->attribute.data.size));

    if (!zigbee_endpoint_is_active(static_cast<uint8_t>(message->info.dst_endpoint)) ||
        message->info.cluster != ESP_ZB_ZCL_CLUSTER_ID_ON_OFF ||
        message->attribute.id != ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID ||
        message->attribute.data.type != ESP_ZB_ZCL_ATTR_TYPE_BOOL) {
        return ESP_OK;
    }

    bool on = false;
    if (message->attribute.data.value != nullptr) {
        on = *static_cast<bool *>(message->attribute.data.value);
    }
    if (g_zigbee_applying_p4_state &&
        g_zigbee_applying_p4_state_endpoint == static_cast<uint8_t>(message->info.dst_endpoint)) {
        ESP_LOGI(kTag,
                 "Zigbee OnOff local state updated from P4: endpoint=%u state=%s",
                 static_cast<unsigned>(message->info.dst_endpoint),
                 on ? "on" : "off");
        return ESP_OK;
    }
    ++g_zigbee_commands_received;
    remember_zigbee_onoff_state(static_cast<uint8_t>(message->info.dst_endpoint), on);
    ESP_LOGI(kTag,
             "Zigbee OnOff command accepted: endpoint=%u state=%s commands=%lu",
             static_cast<unsigned>(message->info.dst_endpoint),
             on ? "on" : "off",
             static_cast<unsigned long>(g_zigbee_commands_received));
    report_zigbee_onoff_state(static_cast<uint8_t>(message->info.dst_endpoint), on);
    send_zigbee_onoff_command_to_p4(static_cast<uint8_t>(message->info.dst_endpoint), on);
    return ESP_OK;
}

esp_err_t zigbee_default_response_handler(const esp_zb_zcl_cmd_default_resp_message_t *message)
{
    if (message == nullptr) {
        return ESP_FAIL;
    }

    if (message->status_code == ESP_ZB_ZCL_STATUS_SUCCESS) {
        ESP_LOGD(kTag,
                 "Zigbee default response: cluster=0x%04x cmd=0x%02x status=0x%02x",
                 static_cast<unsigned>(message->info.cluster),
                 static_cast<unsigned>(message->resp_to_cmd),
                 static_cast<unsigned>(message->status_code));
    } else {
        ESP_LOGW(kTag,
                 "Zigbee default response error: cluster=0x%04x cmd=0x%02x status=0x%02x",
                 static_cast<unsigned>(message->info.cluster),
                 static_cast<unsigned>(message->resp_to_cmd),
                 static_cast<unsigned>(message->status_code));
    }
    return ESP_OK;
}

esp_err_t zigbee_action_handler(esp_zb_core_action_callback_id_t callback_id, const void *message)
{
    switch (callback_id) {
    case ESP_ZB_CORE_SET_ATTR_VALUE_CB_ID:
        return zigbee_attribute_handler(static_cast<const esp_zb_zcl_set_attr_value_message_t *>(message));
    case ESP_ZB_CORE_CMD_DEFAULT_RESP_CB_ID:
        return zigbee_default_response_handler(static_cast<const esp_zb_zcl_cmd_default_resp_message_t *>(message));
    default:
        ESP_LOGW(kTag, "unsupported Zigbee action callback: 0x%x", static_cast<unsigned>(callback_id));
        return ESP_OK;
    }
}

bool wait_for_onoff_mappings(std::vector<zigbee_mirror::Mapping> *mappings)
{
    bool logged_waiting = false;
    while (true) {
        std::vector<zigbee_mirror::Mapping> snapshot = endpoint_config_snapshot();
        std::vector<zigbee_mirror::Mapping> endpoints = onoff_endpoint_mappings(snapshot);
        if (!endpoints.empty()) {
            if (mappings != nullptr) {
                *mappings = std::move(endpoints);
            }
            return true;
        }

        g_zigbee_waiting_for_config = true;
        if (!logged_waiting) {
            ESP_LOGI(kTag, "Zigbee stack waiting for switch/light mappings from P4");
            logged_waiting = true;
        }
        vTaskDelay(pdMS_TO_TICKS(ZM_H2_ZIGBEE_ENDPOINT_WAIT_MS));
    }
}

void zigbee_task(void *arg)
{
    (void)arg;

    std::vector<zigbee_mirror::Mapping> onoff_mappings;
    if (!wait_for_onoff_mappings(&onoff_mappings)) {
        ESP_LOGE(kTag, "Zigbee stack failed to find switch/light mappings");
        g_zigbee_task_started = false;
        vTaskDelete(nullptr);
        return;
    }
    g_zigbee_waiting_for_config = false;

    ESP_LOGI(kTag,
             "starting Zigbee router OnOff endpoints: count=%u first_endpoint=%u max_children=%u",
             static_cast<unsigned>(onoff_mappings.size()),
             static_cast<unsigned>(onoff_mappings[0].endpoint_id),
             static_cast<unsigned>(kZigbeeRouterMaxChildren));

    esp_zb_cfg_t network_config = zigbee_router_config();
    esp_zb_init(&network_config);

    esp_zb_mains_power_outlet_cfg_t outlet_config = ESP_ZB_DEFAULT_MAINS_POWER_OUTLET_CONFIG();
    esp_zb_on_off_light_cfg_t light_config = ESP_ZB_DEFAULT_ON_OFF_LIGHT_CONFIG();
    esp_zb_ep_list_t *endpoint_list = esp_zb_ep_list_create();
    if (endpoint_list == nullptr) {
        ESP_LOGE(kTag, "failed to create Zigbee endpoint list");
        g_zigbee_task_started = false;
        vTaskDelete(nullptr);
        return;
    }

    for (const zigbee_mirror::Mapping &mapping : onoff_mappings) {
        const char *zigbee_device = "unknown";
        esp_err_t endpoint_err = ESP_ERR_INVALID_ARG;
        if (mapping.domain == zigbee_mirror::EntityDomain::Light) {
            zigbee_device = "on/off light";
            endpoint_err = add_on_off_light_endpoint(endpoint_list, &light_config, mapping.endpoint_id);
        } else {
            zigbee_device = "mains power outlet";
            endpoint_err = add_mains_power_outlet_endpoint(endpoint_list, &outlet_config, mapping.endpoint_id);
        }

        if (endpoint_err != ESP_OK) {
            ESP_LOGE(kTag,
                     "failed to create Zigbee %s endpoint: endpoint=%u err=%s",
                     zigbee_device,
                     static_cast<unsigned>(mapping.endpoint_id),
                     esp_err_to_name(endpoint_err));
            g_zigbee_task_started = false;
            vTaskDelete(nullptr);
            return;
        }

        const esp_err_t manufacturer_err = add_basic_manufacturer_info(endpoint_list, mapping.endpoint_id);
        if (manufacturer_err != ESP_OK) {
            ESP_LOGW(kTag,
                     "failed to set Zigbee manufacturer info: endpoint=%u err=%s",
                     static_cast<unsigned>(mapping.endpoint_id),
                     esp_err_to_name(manufacturer_err));
        }

        ESP_LOGI(kTag,
                 "Zigbee %s endpoint prepared: endpoint=%u name=%s entity=%s",
                 zigbee_device,
                 static_cast<unsigned>(mapping.endpoint_id),
                 mapping.name.c_str(),
                 mapping.entity_id.c_str());
    }

    const esp_err_t register_err = esp_zb_device_register(endpoint_list);
    if (register_err != ESP_OK) {
        ESP_LOGE(kTag, "failed to register Zigbee endpoints: %s", esp_err_to_name(register_err));
        g_zigbee_task_started = false;
        vTaskDelete(nullptr);
        return;
    }
    esp_zb_core_action_handler_register(zigbee_action_handler);
    esp_zb_set_primary_network_channel_set(ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK);
    esp_zb_bdb_set_scan_duration(kZigbeeBdbScanDuration);

    set_zigbee_active_endpoints(onoff_mappings);
    ESP_ERROR_CHECK(esp_zb_start(false));
    g_zigbee_started = true;
    ESP_LOGI(kTag,
             "Zigbee router stack started: endpoints=%u primary_endpoint=%u channel_mask=0x%08lx bdb_scan_duration=%u",
             static_cast<unsigned>(g_zigbee_active_endpoint_count),
             static_cast<unsigned>(g_zigbee_endpoint_id),
             static_cast<unsigned long>(ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK),
             static_cast<unsigned>(kZigbeeBdbScanDuration));
    esp_zb_stack_main_loop();
}

void start_zigbee_runtime()
{
    esp_zb_platform_config_t platform_config = {};
    platform_config.radio_config.radio_mode = ZB_RADIO_MODE_NATIVE;
    platform_config.host_config.host_connection_mode = ZB_HOST_CONNECTION_MODE_NONE;

    const esp_err_t err = esp_zb_platform_config(&platform_config);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "Zigbee platform config failed: %s", esp_err_to_name(err));
        return;
    }

    g_zigbee_platform_configured = true;
    if (xTaskCreate(zigbee_task,
                    "zigbee_main",
                    ZM_H2_ZIGBEE_TASK_STACK_SIZE,
                    nullptr,
                    5,
                    nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to start Zigbee task");
        return;
    }
    g_zigbee_task_started = true;
}
#else
esp_err_t apply_zigbee_onoff_state_from_p4(uint8_t endpoint_id, bool on)
{
    (void)endpoint_id;
    (void)on;
    return ESP_ERR_NOT_SUPPORTED;
}

void start_zigbee_runtime()
{
    ESP_LOGW(kTag, "ESP Zigbee SDK headers not found in this build environment");
    ESP_LOGW(kTag, "firmware skeleton will build only after Zigbee SDK integration is configured");
}
#endif

} // namespace

#if ZM_HAS_ESP_ZIGBEE
extern "C" void esp_zb_app_signal_handler(esp_zb_app_signal_t *signal_struct)
{
    if (signal_struct == nullptr || signal_struct->p_app_signal == nullptr) {
        ESP_LOGW(kTag, "Zigbee signal handler received empty signal");
        return;
    }

    const esp_zb_app_signal_type_t signal_type =
        static_cast<esp_zb_app_signal_type_t>(*signal_struct->p_app_signal);
    const esp_err_t status = signal_struct->esp_err_status;

    switch (signal_type) {
    case ESP_ZB_ZDO_SIGNAL_SKIP_STARTUP:
        record_zigbee_signal(signal_type, status, "Zigbee initialization requested");
        ESP_LOGI(kTag, "Zigbee initializing");
        esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_INITIALIZATION);
        break;
    case ESP_ZB_ZDO_SIGNAL_LEAVE: {
        auto *leave = static_cast<esp_zb_zdo_signal_leave_params_t *>(
            esp_zb_app_signal_get_params(signal_struct->p_app_signal));
        const uint8_t leave_type = leave != nullptr ? leave->leave_type : 0xff;
        g_zigbee_joined = false;
        g_zigbee_factory_new = esp_zb_bdb_is_factory_new();
        clear_zigbee_network_snapshot();
        clear_zigbee_pairing_state(true);
        char event[128] = {};
        std::snprintf(event,
                      sizeof(event),
                      "Zigbee leave signal: type=%u factory_new=%s",
                      static_cast<unsigned>(leave_type),
                      g_zigbee_factory_new ? "true" : "false");

        if (status == ESP_OK &&
            leave_type == ESP_ZB_NWK_LEAVE_TYPE_RESET &&
            !g_zigbee_factory_new &&
            !g_zigbee_unpair_reset_scheduled) {
            g_zigbee_factory_new = true;
            g_zigbee_unpair_reset_scheduled = true;
            std::snprintf(event,
                          sizeof(event),
                          "Zigbee coordinator removal detected; factory reset scheduled");
            esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_factory_reset_cb), 0, 250);
            ESP_LOGW(kTag, "Zigbee leave without rejoin did not clear storage; scheduling factory reset");
        }

        record_zigbee_signal(signal_type, status, event);
        ESP_LOGI(kTag, "%s status=%s", event, esp_err_to_name(status));
        break;
    }
    case ESP_ZB_ZDO_SIGNAL_LEAVE_INDICATION: {
        auto *leave = static_cast<esp_zb_zdo_signal_leave_indication_params_t *>(
            esp_zb_app_signal_get_params(signal_struct->p_app_signal));
        const uint16_t short_addr = leave != nullptr ? leave->short_addr : kZigbeeInvalidShortAddress;
        const uint8_t rejoin = leave != nullptr ? leave->rejoin : 0xff;
        const bool local = leave != nullptr &&
                           ((g_zigbee_short_address != 0 && short_addr == g_zigbee_short_address) ||
                            zigbee_ieee_address_is_local(leave->device_addr));

        char event[160] = {};
        if (status == ESP_OK && local && rejoin == 0 && !g_zigbee_unpair_reset_scheduled) {
            g_zigbee_joined = false;
            g_zigbee_factory_new = true;
            g_zigbee_unpair_reset_scheduled = true;
            clear_zigbee_network_snapshot();
            clear_zigbee_pairing_state(true);
            std::snprintf(event,
                          sizeof(event),
                          "Zigbee coordinator leave indication for this device; factory reset scheduled");
            esp_zb_scheduler_alarm(reinterpret_cast<esp_zb_callback_t>(zigbee_factory_reset_cb), 0, 250);
            ESP_LOGW(kTag, "%s", event);
        } else {
            std::snprintf(event,
                          sizeof(event),
                          "Zigbee leave indication: short=0x%04hx rejoin=%u local=%s",
                          short_addr,
                          static_cast<unsigned>(rejoin),
                          local ? "true" : "false");
        }
        record_zigbee_signal(signal_type, status, event);
        ESP_LOGI(kTag, "%s status=%s", event, esp_err_to_name(status));
        break;
    }
    case ESP_ZB_BDB_SIGNAL_DEVICE_FIRST_START:
    case ESP_ZB_BDB_SIGNAL_DEVICE_REBOOT:
        if (status == ESP_OK) {
            g_zigbee_stack_ready = true;
            g_zigbee_factory_new = esp_zb_bdb_is_factory_new();
            ESP_LOGI(kTag,
                     "Zigbee device started in %s factory-reset mode",
                     g_zigbee_factory_new ? "" : "non");
            if (g_zigbee_factory_new) {
                if (g_zigbee_pairing_requested) {
                    record_zigbee_signal(signal_type,
                                         status,
                                         "Zigbee factory-new; starting queued P4 pairing request");
                    ESP_LOGI(kTag, "Zigbee starting network steering from queued P4 request");
                    start_armed_zigbee_pairing_if_needed();
                } else {
                    record_zigbee_signal(signal_type,
                                         status,
                                         "Zigbee factory-new; waiting for explicit P4 pairing request");
                    ESP_LOGI(kTag, "Zigbee factory-new; waiting for explicit P4 pairing request");
                }
            } else {
                g_zigbee_joined = true;
                clear_zigbee_pairing_state(true);
                update_zigbee_network_snapshot();
                record_zigbee_signal(signal_type,
                                     status,
                                     "Zigbee device rebooted on existing network");
                ESP_LOGI(kTag, "Zigbee device rebooted on existing network");
                request_zigbee_device_announcement("device reboot");
            }
        } else {
            g_zigbee_stack_ready = false;
            g_zigbee_factory_new = false;
            clear_zigbee_network_snapshot();
            record_zigbee_signal(signal_type, status, "Zigbee stack initialization failed");
            ESP_LOGW(kTag, "Zigbee stack initialization failed: %s", esp_err_to_name(status));
        }
        break;
    case ESP_ZB_BDB_SIGNAL_STEERING:
        if (status == ESP_OK) {
            clear_zigbee_pairing_state(true);
            esp_zb_ieee_addr_t extended_pan_id = {};
            esp_zb_get_extended_pan_id(extended_pan_id);
            g_zigbee_joined = true;
            g_zigbee_factory_new = false;
            update_zigbee_network_snapshot();
            char event[160] = {};
            std::snprintf(event,
                          sizeof(event),
                          "Zigbee joined network: pan=0x%04hx channel=%u short=0x%04hx",
                          g_zigbee_pan_id,
                          static_cast<unsigned>(g_zigbee_channel),
                          g_zigbee_short_address);
            record_zigbee_signal(signal_type, status, event);
            ESP_LOGI(kTag,
                     "Zigbee joined network: pan=0x%04hx channel=%u short=0x%04hx ext_pan=%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x",
                     esp_zb_get_pan_id(),
                     static_cast<unsigned>(esp_zb_get_current_channel()),
                     esp_zb_get_short_address(),
                     extended_pan_id[7],
                     extended_pan_id[6],
                     extended_pan_id[5],
                     extended_pan_id[4],
                     extended_pan_id[3],
                     extended_pan_id[2],
                     extended_pan_id[1],
                     extended_pan_id[0]);
            request_zigbee_device_announcement("network steering");
        } else {
            g_zigbee_joined = false;
            g_zigbee_factory_new = esp_zb_bdb_is_factory_new();
            clear_zigbee_network_snapshot();
            char event[128] = {};
            const bool retry = schedule_zigbee_steering_retry_if_active(status, "failed", event, sizeof(event));
            record_zigbee_signal(signal_type, status, event);
            ESP_LOGW(kTag, "%s", event);
            if (!retry) {
                clear_zigbee_pairing_state(true);
                ESP_LOGW(kTag, "Zigbee network steering stopped; waiting for another P4 pairing request");
            }
        }
        break;
    case ESP_ZB_BDB_SIGNAL_STEERING_CANCELLED:
        clear_zigbee_pairing_state(true);
        g_zigbee_joined = false;
        g_zigbee_factory_new = esp_zb_bdb_is_factory_new();
        clear_zigbee_network_snapshot();
        record_zigbee_signal(signal_type, status, "Zigbee network steering cancelled");
        ESP_LOGI(kTag, "Zigbee network steering cancelled: %s", esp_err_to_name(status));
        break;
    case ESP_ZB_NWK_SIGNAL_NO_ACTIVE_LINKS_LEFT:
        update_zigbee_network_snapshot();
        record_zigbee_signal(signal_type, status, "Zigbee has no active NWK links; requesting device announcement");
        ESP_LOGW(kTag,
                 "Zigbee has no active NWK links left: status=%s short=0x%04hx channel=%u",
                 esp_err_to_name(status),
                 g_zigbee_short_address,
                 static_cast<unsigned>(g_zigbee_channel));
        request_zigbee_device_announcement("no active links");
        break;
    default:
        record_zigbee_signal(signal_type, status, "Zigbee signal received");
        ESP_LOGI(kTag,
                 "Zigbee signal: %s (0x%x), status=%s",
                 esp_zb_zdo_signal_to_string(signal_type),
                 static_cast<unsigned>(signal_type),
                 esp_err_to_name(status));
        break;
    }
}
#endif

extern "C" void app_main(void)
{
    ESP_LOGI(kTag,
             "starting %s version=%s build=%s",
             ZM_FIRMWARE_NAME,
             ZM_FIRMWARE_VERSION,
             ZM_BUILD_TIMESTAMP);
    initialise_nvs();
    initialise_endpoint_config_runtime();
    initialise_zigbee_scan_runtime();
    load_endpoint_config_from_nvs();
    log_supported_endpoint_types();
    start_runtime_uart_agent();
    start_debug_heartbeat();
    start_zigbee_runtime();
    schedule_running_app_validation();
}
