#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace zigbee_mirror {

enum class EntityDomain : uint8_t {
    Unknown = 0,
    Switch = 1,
    Light = 2,
    Sensor = 3,
    BinarySensor = 4,
};

enum class SensorKind : uint8_t {
    Generic = 0,
    Temperature = 1,
    Humidity = 2,
    Illuminance = 3,
    Battery = 4,
};

struct Mapping {
    uint8_t endpoint_id = 0;
    EntityDomain domain = EntityDomain::Unknown;
    SensorKind sensor_kind = SensorKind::Generic;
    std::string name;
    std::string entity_id;
};

const char *to_string(EntityDomain domain);
const char *to_string(SensorKind kind);

EntityDomain parse_entity_domain(std::string_view value);
SensorKind parse_sensor_kind(std::string_view value);
EntityDomain domain_from_entity_id(std::string_view entity_id);

bool is_control_domain(EntityDomain domain);
bool is_read_only_domain(EntityDomain domain);

std::string validate_mapping(const Mapping &mapping);
std::string validate_mappings(const std::vector<Mapping> &mappings);

} // namespace zigbee_mirror
