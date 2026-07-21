#pragma once

#include <cstdint>
#include <string>

namespace zigbee_mirror {

struct MqttTelemetry {
    bool bridge_ready = false;
    bool ha_connected = false;
    bool h2_connected = false;
    bool zigbee_joined = false;
    bool sync_problem = false;
    bool update_available = false;
    uint32_t mapping_count = 0;
    uint32_t active_endpoint_count = 0;
    uint32_t stale_endpoint_count = 0;
    uint32_t out_of_sync_count = 0;
    uint64_t uptime_seconds = 0;
    std::string p4_version;
    std::string h2_version;
    std::string last_error;
};

bool validate_mqtt_topic_prefix(const std::string &value,
                                size_t max_length,
                                std::string *error = nullptr);
std::string mqtt_telemetry_to_json(const MqttTelemetry &telemetry);
std::string mqtt_device_discovery_to_json(const std::string &device_id,
                                          const std::string &device_name,
                                          const std::string &base_topic,
                                          const std::string &software_version);

} // namespace zigbee_mirror
