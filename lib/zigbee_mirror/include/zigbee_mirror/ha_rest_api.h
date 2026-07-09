#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "zigbee_mirror/mapping.h"

namespace zigbee_mirror {

struct HaEntityInfo {
    std::string entity_id;
    std::string name;
    std::string state;
    std::string device_class;
    std::string unit;
    EntityDomain domain = EntityDomain::Unknown;
    SensorKind sensor_kind = SensorKind::Generic;
};

SensorKind infer_sensor_kind(const std::string &device_class, const std::string &unit);
bool parse_ha_state_object_json(std::string_view state_json,
                                EntityDomain filter_domain,
                                HaEntityInfo *entity,
                                bool *matched,
                                std::string *error = nullptr);
bool parse_ha_states_json(const std::string &json,
                          EntityDomain filter_domain,
                          std::vector<HaEntityInfo> *entities,
                          std::string *error = nullptr);
std::string ha_entity_to_json(const HaEntityInfo &entity);
std::string ha_entities_to_json(const std::vector<HaEntityInfo> &entities);

} // namespace zigbee_mirror
