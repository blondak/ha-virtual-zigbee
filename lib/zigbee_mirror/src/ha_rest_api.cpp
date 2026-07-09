#include "zigbee_mirror/ha_rest_api.h"

#include <sstream>
#include <utility>

#include "zigbee_mirror/config.h"
#include "zigbee_mirror/json.h"

namespace zigbee_mirror {
namespace {

void set_error(std::string *error, const std::string &message)
{
    if (error != nullptr) {
        *error = message;
    }
}

std::string field_string_or_empty(const json::Value &object, std::string_view key)
{
    std::string value;
    if (!json::string_field(object, key, &value)) {
        return {};
    }
    return value;
}

bool entity_from_state_object(const json::Value &item,
                              EntityDomain filter_domain,
                              HaEntityInfo *entity,
                              bool *matched,
                              std::string *error)
{
    if (matched != nullptr) {
        *matched = false;
    }
    if (entity == nullptr) {
        set_error(error, "entity output is null");
        return false;
    }
    if (item.type != json::Value::Type::Object) {
        return true;
    }

    std::string entity_id;
    if (!json::string_field(item, "entity_id", &entity_id)) {
        set_error(error, "HA state entity_id must be a string");
        return false;
    }
    if (entity_id.empty()) {
        return true;
    }

    const EntityDomain domain = domain_from_entity_id(entity_id);
    if (filter_domain != EntityDomain::Unknown && domain != filter_domain) {
        return true;
    }
    if (domain == EntityDomain::Unknown) {
        return true;
    }

    HaEntityInfo parsed;
    parsed.entity_id = entity_id;
    parsed.domain = domain;
    parsed.state = field_string_or_empty(item, "state");

    const json::Value *attributes = json::field(item, "attributes");
    if (attributes != nullptr && attributes->type == json::Value::Type::Object) {
        parsed.name = field_string_or_empty(*attributes, "friendly_name");
        parsed.device_class = field_string_or_empty(*attributes, "device_class");
        parsed.unit = field_string_or_empty(*attributes, "unit_of_measurement");
    }

    if (parsed.name.empty()) {
        parsed.name = parsed.entity_id;
    }
    if (parsed.domain == EntityDomain::Sensor) {
        parsed.sensor_kind = infer_sensor_kind(parsed.device_class, parsed.unit);
    }

    *entity = std::move(parsed);
    if (matched != nullptr) {
        *matched = true;
    }
    return true;
}

} // namespace

SensorKind infer_sensor_kind(const std::string &device_class, const std::string &unit)
{
    if (device_class == "temperature" || unit == "\xC2\xB0" "C" || unit == "\xC2\xB0" "F" || unit == "C" || unit == "F") {
        return SensorKind::Temperature;
    }
    if (device_class == "humidity" || unit == "%") {
        return SensorKind::Humidity;
    }
    if (device_class == "illuminance" || unit == "lx") {
        return SensorKind::Illuminance;
    }
    if (device_class == "battery") {
        return SensorKind::Battery;
    }
    return SensorKind::Generic;
}

bool parse_ha_state_object_json(std::string_view state_json,
                                EntityDomain filter_domain,
                                HaEntityInfo *entity,
                                bool *matched,
                                std::string *error)
{
    json::Value item;
    if (!json::parse(state_json, &item, error)) {
        return false;
    }
    return entity_from_state_object(item, filter_domain, entity, matched, error);
}

bool parse_ha_states_json(const std::string &states_json,
                          EntityDomain filter_domain,
                          std::vector<HaEntityInfo> *entities,
                          std::string *error)
{
    if (entities == nullptr) {
        set_error(error, "entities output is null");
        return false;
    }

    json::Value root;
    if (!json::parse(states_json, &root, error)) {
        return false;
    }
    if (root.type != json::Value::Type::Array) {
        set_error(error, "HA states response must be an array");
        return false;
    }

    std::vector<HaEntityInfo> parsed;
    for (const json::Value &item : root.array_value) {
        HaEntityInfo entity;
        bool matched = false;
        if (!entity_from_state_object(item, filter_domain, &entity, &matched, error)) {
            return false;
        }
        if (matched) {
            parsed.push_back(std::move(entity));
        }
    }

    *entities = std::move(parsed);
    return true;
}

std::string ha_entity_to_json(const HaEntityInfo &entity)
{
    std::ostringstream out;
    out << "{\"entityId\":\"" << json_escape(entity.entity_id) << "\""
        << ",\"name\":\"" << json_escape(entity.name) << "\""
        << ",\"state\":\"" << json_escape(entity.state) << "\""
        << ",\"domain\":\"" << to_string(entity.domain) << "\""
        << ",\"deviceClass\":\"" << json_escape(entity.device_class) << "\""
        << ",\"unit\":\"" << json_escape(entity.unit) << "\""
        << ",\"sensorKind\":\"" << to_string(entity.sensor_kind) << "\""
        << "}";
    return out.str();
}

std::string ha_entities_to_json(const std::vector<HaEntityInfo> &entities)
{
    std::ostringstream out;
    out << '[';
    for (size_t i = 0; i < entities.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        out << ha_entity_to_json(entities[i]);
    }
    out << ']';
    return out.str();
}

} // namespace zigbee_mirror
