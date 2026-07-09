#include "zigbee_mirror/mapping.h"

#include <unordered_set>

namespace zigbee_mirror {
namespace {

bool has_control_character(std::string_view value)
{
    for (const char c : value) {
        if (static_cast<unsigned char>(c) < 0x20) {
            return true;
        }
    }
    return false;
}

bool starts_with(std::string_view value, std::string_view prefix)
{
    return value.size() >= prefix.size() && value.substr(0, prefix.size()) == prefix;
}

} // namespace

const char *to_string(EntityDomain domain)
{
    switch (domain) {
    case EntityDomain::Switch:
        return "switch";
    case EntityDomain::Light:
        return "light";
    case EntityDomain::Sensor:
        return "sensor";
    case EntityDomain::BinarySensor:
        return "binary_sensor";
    case EntityDomain::Unknown:
        return "unknown";
    }
    return "unknown";
}

const char *to_string(SensorKind kind)
{
    switch (kind) {
    case SensorKind::Generic:
        return "generic";
    case SensorKind::Temperature:
        return "temperature";
    case SensorKind::Humidity:
        return "humidity";
    case SensorKind::Illuminance:
        return "illuminance";
    case SensorKind::Battery:
        return "battery";
    }
    return "generic";
}

EntityDomain parse_entity_domain(std::string_view value)
{
    if (value == "switch") {
        return EntityDomain::Switch;
    }
    if (value == "light") {
        return EntityDomain::Light;
    }
    if (value == "sensor") {
        return EntityDomain::Sensor;
    }
    if (value == "binary_sensor") {
        return EntityDomain::BinarySensor;
    }
    return EntityDomain::Unknown;
}

SensorKind parse_sensor_kind(std::string_view value)
{
    if (value == "temperature") {
        return SensorKind::Temperature;
    }
    if (value == "humidity") {
        return SensorKind::Humidity;
    }
    if (value == "illuminance") {
        return SensorKind::Illuminance;
    }
    if (value == "battery") {
        return SensorKind::Battery;
    }
    return SensorKind::Generic;
}

EntityDomain domain_from_entity_id(std::string_view entity_id)
{
    const size_t dot = entity_id.find('.');
    if (dot == std::string_view::npos) {
        return EntityDomain::Unknown;
    }
    return parse_entity_domain(entity_id.substr(0, dot));
}

bool is_control_domain(EntityDomain domain)
{
    return domain == EntityDomain::Switch || domain == EntityDomain::Light;
}

bool is_read_only_domain(EntityDomain domain)
{
    return domain == EntityDomain::Sensor || domain == EntityDomain::BinarySensor;
}

std::string validate_mapping(const Mapping &mapping)
{
    if (mapping.endpoint_id == 0 || mapping.endpoint_id > 240) {
        return "endpoint_id must be in range 1..240";
    }
    if (mapping.domain == EntityDomain::Unknown) {
        return "domain is unsupported";
    }
    if (mapping.name.empty() || mapping.name.size() > 32) {
        return "name must be 1..32 characters";
    }
    if (has_control_character(mapping.name)) {
        return "name contains a control character";
    }
    if (mapping.entity_id.empty() || mapping.entity_id.size() > 96) {
        return "entity_id must be 1..96 characters";
    }
    if (has_control_character(mapping.entity_id)) {
        return "entity_id contains a control character";
    }

    const std::string expected_prefix = std::string(to_string(mapping.domain)) + ".";
    if (!starts_with(mapping.entity_id, expected_prefix)) {
        return "entity_id domain does not match mapping domain";
    }

    if (mapping.domain != EntityDomain::Sensor && mapping.sensor_kind != SensorKind::Generic) {
        return "sensor_kind is only valid for sensor mappings";
    }

    return {};
}

std::string validate_mappings(const std::vector<Mapping> &mappings)
{
    std::unordered_set<uint8_t> endpoints;
    std::unordered_set<std::string> entity_ids;

    for (const auto &mapping : mappings) {
        const std::string error = validate_mapping(mapping);
        if (!error.empty()) {
            return error;
        }
        if (!endpoints.insert(mapping.endpoint_id).second) {
            return "duplicate endpoint_id";
        }
        if (!entity_ids.insert(mapping.entity_id).second) {
            return "duplicate entity_id";
        }
    }

    return {};
}

} // namespace zigbee_mirror
