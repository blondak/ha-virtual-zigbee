#include "zigbee_mirror/bridge_logic.h"

#include <cstdlib>
#include <utility>

namespace zigbee_mirror {

bool MirrorRegistry::set_mappings(std::vector<Mapping> mappings, std::string *error)
{
    const std::string validation_error = validate_mappings(mappings);
    if (!validation_error.empty()) {
        if (error != nullptr) {
            *error = validation_error;
        }
        return false;
    }

    mappings_ = std::move(mappings);
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

const std::vector<Mapping> &MirrorRegistry::mappings() const
{
    return mappings_;
}

const Mapping *MirrorRegistry::find_by_endpoint(uint8_t endpoint_id) const
{
    for (const auto &mapping : mappings_) {
        if (mapping.endpoint_id == endpoint_id) {
            return &mapping;
        }
    }
    return nullptr;
}

const Mapping *MirrorRegistry::find_by_entity(std::string_view entity_id) const
{
    for (const auto &mapping : mappings_) {
        if (mapping.entity_id == entity_id) {
            return &mapping;
        }
    }
    return nullptr;
}

bool MirrorRegistry::command_to_ha(const ZigbeeCommand &command, HaServiceCall *call, std::string *error) const
{
    const Mapping *mapping = find_by_endpoint(command.endpoint_id);
    if (mapping == nullptr) {
        if (error != nullptr) {
            *error = "unknown endpoint";
        }
        return false;
    }

    if (is_read_only_domain(mapping->domain)) {
        if (error != nullptr) {
            *error = "endpoint is read-only";
        }
        return false;
    }

    if (!command.has_onoff && !command.brightness.has_value()) {
        if (error != nullptr) {
            *error = "command does not contain a supported action";
        }
        return false;
    }

    HaServiceCall result;
    result.endpoint_id = mapping->endpoint_id;
    result.domain = to_string(mapping->domain);
    result.entity_id = mapping->entity_id;

    if (mapping->domain == EntityDomain::Switch) {
        if (!command.has_onoff) {
            if (error != nullptr) {
                *error = "switch command requires on/off state";
            }
            return false;
        }
        result.service = command.on ? "turn_on" : "turn_off";
    } else if (mapping->domain == EntityDomain::Light) {
        if (command.has_onoff && !command.on && !command.brightness.has_value()) {
            result.service = "turn_off";
        } else {
            result.service = "turn_on";
            result.brightness = command.brightness;
        }
    } else {
        if (error != nullptr) {
            *error = "unsupported control domain";
        }
        return false;
    }

    if (call != nullptr) {
        *call = std::move(result);
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool MirrorRegistry::state_to_zigbee(const HaState &state, ZigbeeReport *report, std::string *error) const
{
    const Mapping *mapping = find_by_entity(state.entity_id);
    if (mapping == nullptr) {
        if (error != nullptr) {
            *error = "state entity is not mapped";
        }
        return false;
    }

    ZigbeeReport result;
    result.endpoint_id = mapping->endpoint_id;
    result.domain = mapping->domain;

    switch (mapping->domain) {
    case EntityDomain::Switch:
    case EntityDomain::Light:
    case EntityDomain::BinarySensor:
        result.has_onoff = true;
        result.on = is_truthy_ha_state(state.state);
        result.brightness = state.brightness;
        break;
    case EntityDomain::Sensor:
        if (!state.numeric_value.has_value()) {
            char *end = nullptr;
            const double parsed = std::strtod(state.state.c_str(), &end);
            if (end == state.state.c_str() || *end != '\0') {
                if (error != nullptr) {
                    *error = "sensor state is not numeric";
                }
                return false;
            }
            result.numeric_value = parsed;
        } else {
            result.numeric_value = state.numeric_value;
        }
        break;
    case EntityDomain::Unknown:
        if (error != nullptr) {
            *error = "unknown domain";
        }
        return false;
    }

    if (report != nullptr) {
        *report = result;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool is_truthy_ha_state(std::string_view state)
{
    return state == "on" || state == "open" || state == "opening" || state == "detected" ||
           state == "motion" || state == "home" || state == "unlocked";
}

} // namespace zigbee_mirror
