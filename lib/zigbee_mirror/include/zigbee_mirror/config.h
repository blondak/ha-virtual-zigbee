#pragma once

#include <string>
#include <vector>

#include "zigbee_mirror/mapping.h"

namespace zigbee_mirror {

struct HaConnectionConfig {
    std::string url;
    std::string connect_address;
    std::string token;
    bool token_configured = false;
    std::string tls_mode = "system";
    std::string websocket_tls_mode = "inherit";
    std::string ca_cert_pem;
    bool ca_cert_configured = false;
    bool skip_cert_common_name_check = false;
};

struct BridgeConfig {
    std::string device_name = "Zigbee Mirror";
    bool setup_completed = false;
    HaConnectionConfig home_assistant;
    std::vector<Mapping> mappings;
};

std::string json_escape(const std::string &value);
std::string mapping_to_json(const Mapping &mapping);
std::string mappings_to_json(const std::vector<Mapping> &mappings);
std::string config_to_redacted_json(const BridgeConfig &config);
std::string config_to_backup_json(const BridgeConfig &config);
bool setup_required(const BridgeConfig &config);

bool apply_bridge_config_json(const std::string &json, BridgeConfig *config, std::string *error = nullptr);
bool parse_mappings_json(const std::string &json, std::vector<Mapping> *mappings, std::string *error = nullptr);

} // namespace zigbee_mirror
