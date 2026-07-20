#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "zigbee_mirror/mapping.h"

namespace zigbee_mirror {

constexpr uint8_t kFrameSof = 0x7e;
constexpr uint8_t kFrameVersion = 0x01;
constexpr size_t kDefaultMaxPayloadSize = 2048;

enum class FrameType : uint8_t {
    Hello = 1,
    EndpointConfig = 2,
    SetOnOff = 3,
    SetLevel = 4,
    StateReport = 5,
    ZigbeeCommand = 6,
    Status = 7,
    Error = 8,
    Control = 9,
    StateApplied = 10,
};

enum class DecodeStatus : uint8_t {
    NeedMore = 0,
    FrameReady = 1,
    CrcError = 2,
    ProtocolError = 3,
};

enum class StatusCode : uint8_t {
    Booted = 1,
    ZigbeeJoined = 2,
    ZigbeeLeft = 3,
    PairingStarted = 4,
    PairingStopped = 5,
    EndpointConfigApplied = 6,
    Error = 255,
};

struct Frame {
    FrameType type = FrameType::Hello;
    uint16_t sequence = 0;
    std::vector<uint8_t> payload;
};

struct OnOffPayload {
    uint8_t endpoint_id = 0;
    bool on = false;
};

struct LevelPayload {
    uint8_t endpoint_id = 0;
    bool on = false;
    uint8_t brightness = 0;
};

struct EndpointConfigPayload {
    std::vector<Mapping> mappings;
};

struct StatusPayload {
    StatusCode code = StatusCode::Error;
    std::string message;
};

uint16_t crc16_ccitt(const uint8_t *data, size_t length);

std::vector<uint8_t> encode_frame(const Frame &frame);

std::vector<uint8_t> make_onoff_payload(uint8_t endpoint_id, bool on);
bool parse_onoff_payload(const std::vector<uint8_t> &payload, OnOffPayload *out);

std::vector<uint8_t> make_level_payload(uint8_t endpoint_id, bool on, uint8_t brightness);
bool parse_level_payload(const std::vector<uint8_t> &payload, LevelPayload *out);

std::vector<uint8_t> make_endpoint_config_payload(const std::vector<Mapping> &mappings);
bool parse_endpoint_config_payload(const std::vector<uint8_t> &payload, EndpointConfigPayload *out, std::string *error);

std::vector<uint8_t> make_status_payload(StatusCode code, std::string_view message);
bool parse_status_payload(const std::vector<uint8_t> &payload, StatusPayload *out);

class FrameDecoder {
public:
    explicit FrameDecoder(size_t max_payload_size = kDefaultMaxPayloadSize);

    DecodeStatus push(uint8_t byte, Frame *out);
    void reset();

private:
    size_t max_payload_size_;
    size_t expected_size_ = 0;
    std::vector<uint8_t> buffer_;
};

} // namespace zigbee_mirror
