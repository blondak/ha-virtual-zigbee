#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "zigbee_mirror/mapping.h"

namespace zigbee_mirror {

struct ZigbeeCommand {
    uint8_t endpoint_id = 0;
    bool has_onoff = false;
    bool on = false;
    std::optional<uint8_t> brightness;
};

struct HaState {
    std::string entity_id;
    std::string state;
    std::optional<uint8_t> brightness;
    std::optional<double> numeric_value;
};

struct HaServiceCall {
    uint8_t endpoint_id = 0;
    std::string domain;
    std::string service;
    std::string entity_id;
    std::optional<uint8_t> brightness;
};

struct ZigbeeReport {
    uint8_t endpoint_id = 0;
    EntityDomain domain = EntityDomain::Unknown;
    bool has_onoff = false;
    bool on = false;
    std::optional<uint8_t> brightness;
    std::optional<double> numeric_value;
};

class MirrorRegistry {
public:
    bool set_mappings(std::vector<Mapping> mappings, std::string *error);

    const std::vector<Mapping> &mappings() const;
    const Mapping *find_by_endpoint(uint8_t endpoint_id) const;
    const Mapping *find_by_entity(std::string_view entity_id) const;

    bool command_to_ha(const ZigbeeCommand &command, HaServiceCall *call, std::string *error) const;
    bool state_to_zigbee(const HaState &state, ZigbeeReport *report, std::string *error) const;

private:
    std::vector<Mapping> mappings_;
};

bool is_truthy_ha_state(std::string_view state);

} // namespace zigbee_mirror
