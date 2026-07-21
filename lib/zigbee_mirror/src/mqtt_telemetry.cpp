#include "zigbee_mirror/mqtt_telemetry.h"

#include <sstream>

#include "zigbee_mirror/config.h"

namespace zigbee_mirror {
namespace {

void set_error(std::string *error, const std::string &message)
{
    if (error != nullptr) {
        *error = message;
    }
}

const char *json_bool(bool value)
{
    return value ? "true" : "false";
}

void add_binary_sensor(std::ostringstream &out,
                       bool *first,
                       const std::string &key,
                       const std::string &device_id,
                       const std::string &name,
                       const std::string &state_topic,
                       const std::string &availability_topic,
                       const std::string &value_key,
                       const std::string &device_class,
                       const std::string &entity_category = {})
{
    if (!*first) {
        out << ',';
    }
    *first = false;
    out << '"' << key << "\":{\"p\":\"binary_sensor\",\"name\":\"" << json_escape(name)
        << "\",\"unique_id\":\"" << json_escape(device_id + "_" + key)
        << "\",\"state_topic\":\"" << json_escape(state_topic)
        << "\",\"availability_topic\":\"" << json_escape(availability_topic)
        << "\",\"payload_available\":\"online\",\"payload_not_available\":\"offline"
        << "\",\"value_template\":\"{{ 'ON' if value_json." << value_key
        << " else 'OFF' }}\",\"payload_on\":\"ON\",\"payload_off\":\"OFF\"";
    if (!device_class.empty()) {
        out << ",\"device_class\":\"" << json_escape(device_class) << '"';
    }
    if (!entity_category.empty()) {
        out << ",\"entity_category\":\"" << json_escape(entity_category) << '"';
    }
    out << '}';
}

void add_sensor(std::ostringstream &out,
                bool *first,
                const std::string &key,
                const std::string &device_id,
                const std::string &name,
                const std::string &state_topic,
                const std::string &availability_topic,
                const std::string &value_key,
                const std::string &entity_category = {},
                bool enabled_by_default = true,
                const std::string &device_class = {},
                const std::string &unit = {})
{
    if (!*first) {
        out << ',';
    }
    *first = false;
    out << '"' << key << "\":{\"p\":\"sensor\",\"name\":\"" << json_escape(name)
        << "\",\"unique_id\":\"" << json_escape(device_id + "_" + key)
        << "\",\"state_topic\":\"" << json_escape(state_topic)
        << "\",\"availability_topic\":\"" << json_escape(availability_topic)
        << "\",\"payload_available\":\"online\",\"payload_not_available\":\"offline"
        << "\",\"value_template\":\"{{ value_json." << value_key << " }}\"";
    if (!entity_category.empty()) {
        out << ",\"entity_category\":\"" << json_escape(entity_category) << '"';
    }
    if (!enabled_by_default) {
        out << ",\"enabled_by_default\":false";
    }
    if (!device_class.empty()) {
        out << ",\"device_class\":\"" << json_escape(device_class) << '"';
    }
    if (!unit.empty()) {
        out << ",\"unit_of_measurement\":\"" << json_escape(unit) << '"';
    }
    out << '}';
}

} // namespace

bool validate_mqtt_topic_prefix(const std::string &value,
                                size_t max_length,
                                std::string *error)
{
    if (value.empty()) {
        set_error(error, "MQTT topic prefix must not be empty");
        return false;
    }
    if (value.size() > max_length) {
        set_error(error, "MQTT topic prefix is too long");
        return false;
    }
    if (value.front() == '/' || value.back() == '/') {
        set_error(error, "MQTT topic prefix must not start or end with a slash");
        return false;
    }
    for (const unsigned char ch : value) {
        if (ch < 0x20 || ch == 0x7f || ch == '+' || ch == '#') {
            set_error(error, "MQTT topic prefix contains a control character or wildcard");
            return false;
        }
    }
    return true;
}

std::string mqtt_telemetry_to_json(const MqttTelemetry &telemetry)
{
    std::ostringstream out;
    out << "{\"bridge_ready\":" << json_bool(telemetry.bridge_ready)
        << ",\"ha_connected\":" << json_bool(telemetry.ha_connected)
        << ",\"h2_connected\":" << json_bool(telemetry.h2_connected)
        << ",\"zigbee_joined\":" << json_bool(telemetry.zigbee_joined)
        << ",\"sync_problem\":" << json_bool(telemetry.sync_problem)
        << ",\"update_available\":" << json_bool(telemetry.update_available)
        << ",\"mapping_count\":" << telemetry.mapping_count
        << ",\"active_endpoint_count\":" << telemetry.active_endpoint_count
        << ",\"stale_endpoint_count\":" << telemetry.stale_endpoint_count
        << ",\"out_of_sync_count\":" << telemetry.out_of_sync_count
        << ",\"uptime_seconds\":" << telemetry.uptime_seconds
        << ",\"p4_version\":\"" << json_escape(telemetry.p4_version) << '"'
        << ",\"h2_version\":\"" << json_escape(telemetry.h2_version) << '"'
        << ",\"last_error\":";
    if (telemetry.last_error.empty()) {
        out << "null";
    } else {
        out << '"' << json_escape(telemetry.last_error) << '"';
    }
    out << '}';
    return out.str();
}

std::string mqtt_device_discovery_to_json(const std::string &device_id,
                                          const std::string &device_name,
                                          const std::string &base_topic,
                                          const std::string &software_version)
{
    const std::string state_topic = base_topic + "/state";
    const std::string availability_topic = base_topic + "/availability";
    std::ostringstream out;
    out << "{\"device\":{\"identifiers\":[\"" << json_escape(device_id)
        << "\"],\"name\":\"" << json_escape(device_name)
        << "\",\"manufacturer\":\"Zigbee Mirror\",\"model\":\"ESP32-P4 + ESP32-H2\""
        << ",\"sw_version\":\"" << json_escape(software_version)
        << "\"},\"origin\":{\"name\":\"Zigbee Mirror\",\"sw_version\":\""
        << json_escape(software_version)
        << "\",\"support_url\":\"https://github.com/blondak/ha-virtual-zigbee\"},\"components\":{";

    bool first = true;
    add_binary_sensor(out, &first, "bridge_ready", device_id, "Bridge ready", state_topic, availability_topic,
                      "bridge_ready", "connectivity");
    add_binary_sensor(out, &first, "ha_connected", device_id, "Home Assistant connection", state_topic, availability_topic,
                      "ha_connected", "connectivity");
    add_binary_sensor(out, &first, "h2_connected", device_id, "H2 radio connection", state_topic, availability_topic,
                      "h2_connected", "connectivity");
    add_binary_sensor(out, &first, "zigbee_joined", device_id, "Zigbee network", state_topic, availability_topic,
                      "zigbee_joined", "connectivity");
    add_binary_sensor(out, &first, "sync_problem", device_id, "Synchronization problem", state_topic, availability_topic,
                      "sync_problem", "problem", "diagnostic");
    add_binary_sensor(out, &first, "update_available", device_id, "Firmware update", state_topic, availability_topic,
                      "update_available", "update", "diagnostic");
    add_sensor(out, &first, "mapping_count", device_id, "Mappings", state_topic, availability_topic, "mapping_count");
    add_sensor(out, &first, "active_endpoint_count", device_id, "Active endpoints", state_topic, availability_topic,
               "active_endpoint_count");
    add_sensor(out, &first, "stale_endpoint_count", device_id, "Stale endpoints", state_topic, availability_topic,
               "stale_endpoint_count", "diagnostic");
    add_sensor(out, &first, "out_of_sync_count", device_id, "Out-of-sync endpoints", state_topic, availability_topic,
               "out_of_sync_count", "diagnostic");
    add_sensor(out, &first, "p4_version", device_id, "P4 firmware", state_topic, availability_topic, "p4_version",
               "diagnostic", false);
    add_sensor(out, &first, "h2_version", device_id, "H2 firmware", state_topic, availability_topic, "h2_version",
               "diagnostic", false);
    add_sensor(out, &first, "uptime", device_id, "P4 uptime", state_topic, availability_topic, "uptime_seconds",
               "diagnostic", false, "duration", "s");
    add_sensor(out, &first, "last_error", device_id, "Last error", state_topic, availability_topic, "last_error",
               "diagnostic", false);

    out << "}}";
    return out.str();
}

} // namespace zigbee_mirror
