#include "zigbee_mirror/ha_ws_messages.h"

#include <cmath>
#include <cstdint>
#include <sstream>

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

bool ws_string_field_required(const json::Value &object,
                              std::string_view key,
                              std::string *out,
                              std::string *error)
{
    bool present = false;
    if (!json::string_field(object, key, out, &present)) {
        set_error(error, std::string(key) + " must be a string");
        return false;
    }
    if (!present) {
        set_error(error, std::string(key) + " is missing");
        return false;
    }
    return true;
}

bool ws_uint32_field_optional(const json::Value &object,
                              std::string_view key,
                              uint32_t *out,
                              std::string *error)
{
    const json::Value *item = json::field(object, key);
    if (item == nullptr) {
        return true;
    }
    if (item->type != json::Value::Type::Number ||
        item->number_value < 0 ||
        item->number_value > 4294967295.0 ||
        std::floor(item->number_value) != item->number_value) {
        set_error(error, std::string(key) + " must be an unsigned integer");
        return false;
    }
    if (out != nullptr) {
        *out = static_cast<uint32_t>(item->number_value);
    }
    return true;
}

bool ws_bool_field_optional(const json::Value &object,
                            std::string_view key,
                            bool *out,
                            std::string *error)
{
    const json::Value *item = json::field(object, key);
    if (item == nullptr) {
        return true;
    }
    if (item->type != json::Value::Type::Bool) {
        set_error(error, std::string(key) + " must be a boolean");
        return false;
    }
    if (out != nullptr) {
        *out = item->bool_value;
    }
    return true;
}

bool parse_state_changed_event(const json::Value &root, HaWsMessage *message, std::string *error)
{
    const json::Value *event = json::field(root, "event");
    if (event == nullptr || event->type != json::Value::Type::Object) {
        set_error(error, "event must be an object");
        return false;
    }

    std::string event_type;
    if (!ws_string_field_required(*event, "event_type", &event_type, error)) {
        return false;
    }
    message->event_type = event_type;
    if (event_type != "state_changed") {
        return true;
    }

    const json::Value *data = json::field(*event, "data");
    if (data == nullptr || data->type != json::Value::Type::Object) {
        set_error(error, "event.data must be an object");
        return false;
    }

    const json::Value *new_state = json::field(*data, "new_state");
    if (new_state == nullptr || new_state->type == json::Value::Type::Null) {
        return true;
    }
    if (new_state->type != json::Value::Type::Object) {
        set_error(error, "event.data.new_state must be an object or null");
        return false;
    }

    std::string entity_id;
    if (!ws_string_field_required(*new_state, "entity_id", &entity_id, error)) {
        return false;
    }
    std::string state;
    if (!ws_string_field_required(*new_state, "state", &state, error)) {
        return false;
    }

    message->state.entity_id = entity_id;
    message->state.state = state;

    const json::Value *attributes = json::field(*new_state, "attributes");
    if (attributes != nullptr && attributes->type == json::Value::Type::Object) {
        const json::Value *brightness = json::field(*attributes, "brightness");
        if (brightness != nullptr && brightness->type == json::Value::Type::Number &&
            brightness->number_value >= 0 && brightness->number_value <= 255 &&
            std::floor(brightness->number_value) == brightness->number_value) {
            message->state.brightness = static_cast<uint8_t>(brightness->number_value);
        }
    }

    message->has_state = true;
    return true;
}

} // namespace

std::string ha_auth_message(const std::string &token)
{
    return "{\"type\":\"auth\",\"access_token\":\"" + json_escape(token) + "\"}";
}

std::string ha_get_states_message(uint32_t id)
{
    std::ostringstream out;
    out << "{\"id\":" << id << ",\"type\":\"get_states\"}";
    return out.str();
}

std::string ha_subscribe_state_changed_message(uint32_t id)
{
    std::ostringstream out;
    out << "{\"id\":" << id
        << ",\"type\":\"subscribe_events\""
        << ",\"event_type\":\"state_changed\""
        << "}";
    return out.str();
}

std::string ha_call_service_message(uint32_t id, const HaServiceCall &call)
{
    std::ostringstream out;
    out << "{\"id\":" << id
        << ",\"type\":\"call_service\""
        << ",\"domain\":\"" << json_escape(call.domain) << "\""
        << ",\"service\":\"" << json_escape(call.service) << "\""
        << ",\"target\":{\"entity_id\":\"" << json_escape(call.entity_id) << "\"}";

    if (call.brightness.has_value()) {
        out << ",\"service_data\":{\"brightness\":" << static_cast<unsigned>(*call.brightness) << "}";
    }

    out << "}";
    return out.str();
}

bool parse_ha_ws_message(std::string_view message_json,
                         HaWsMessage *message,
                         std::string *error)
{
    if (message == nullptr) {
        set_error(error, "message output is null");
        return false;
    }
    *message = {};

    json::Value root;
    if (!json::parse(message_json, &root, error)) {
        return false;
    }
    if (root.type != json::Value::Type::Object) {
        set_error(error, "Home Assistant WebSocket message must be an object");
        return false;
    }

    std::string type;
    if (!ws_string_field_required(root, "type", &type, error)) {
        return false;
    }
    if (!ws_uint32_field_optional(root, "id", &message->id, error)) {
        return false;
    }

    if (type == "auth_required") {
        message->type = HaWsMessageType::AuthRequired;
        return true;
    }
    if (type == "auth_ok") {
        message->type = HaWsMessageType::AuthOk;
        return true;
    }
    if (type == "auth_invalid") {
        message->type = HaWsMessageType::AuthInvalid;
        std::string auth_message;
        bool present = false;
        if (!json::string_field(root, "message", &auth_message, &present)) {
            set_error(error, "auth_invalid message must be a string");
            return false;
        }
        message->message = present ? auth_message : "authentication failed";
        return true;
    }
    if (type == "result") {
        message->type = HaWsMessageType::Result;
        if (!ws_bool_field_optional(root, "success", &message->success, error)) {
            return false;
        }
        const json::Value *error_object = json::field(root, "error");
        if (error_object != nullptr && error_object->type == json::Value::Type::Object) {
            std::string result_message;
            bool present = false;
            if (!json::string_field(*error_object, "message", &result_message, &present)) {
                set_error(error, "result error message must be a string");
                return false;
            }
            if (present) {
                message->message = result_message;
            }
        }
        return true;
    }
    if (type == "event") {
        message->type = HaWsMessageType::StateChanged;
        return parse_state_changed_event(root, message, error);
    }

    return true;
}

} // namespace zigbee_mirror
