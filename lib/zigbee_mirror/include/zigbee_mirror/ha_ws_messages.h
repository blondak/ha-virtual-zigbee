#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "zigbee_mirror/bridge_logic.h"

namespace zigbee_mirror {

enum class HaWsMessageType {
    Unknown,
    AuthRequired,
    AuthOk,
    AuthInvalid,
    Result,
    StateChanged,
};

struct HaWsMessage {
    HaWsMessageType type = HaWsMessageType::Unknown;
    uint32_t id = 0;
    bool success = false;
    std::string message;
    std::string event_type;
    HaState state;
    bool has_state = false;
};

std::string ha_auth_message(const std::string &token);
std::string ha_get_states_message(uint32_t id);
std::string ha_subscribe_state_changed_message(uint32_t id);
std::string ha_call_service_message(uint32_t id, const HaServiceCall &call);
bool parse_ha_ws_message(std::string_view message_json,
                         HaWsMessage *message,
                         std::string *error = nullptr);

} // namespace zigbee_mirror
