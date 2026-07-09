#include "zigbee_mirror/uart_frame.h"

#include <algorithm>
#include <utility>

namespace zigbee_mirror {
namespace {

constexpr size_t kHeaderSizeWithoutSof = 6;
constexpr size_t kMinimumFrameSize = 1 + kHeaderSizeWithoutSof + 2;

void append_u16_le(std::vector<uint8_t> *out, uint16_t value)
{
    out->push_back(static_cast<uint8_t>(value & 0xff));
    out->push_back(static_cast<uint8_t>((value >> 8) & 0xff));
}

uint16_t read_u16_le(const std::vector<uint8_t> &data, size_t offset)
{
    return static_cast<uint16_t>(data[offset]) |
           static_cast<uint16_t>(static_cast<uint16_t>(data[offset + 1]) << 8);
}

} // namespace

uint16_t crc16_ccitt(const uint8_t *data, size_t length)
{
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < length; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000) != 0) {
                crc = static_cast<uint16_t>((crc << 1) ^ 0x1021);
            } else {
                crc = static_cast<uint16_t>(crc << 1);
            }
        }
    }
    return crc;
}

std::vector<uint8_t> encode_frame(const Frame &frame)
{
    std::vector<uint8_t> out;
    out.reserve(1 + kHeaderSizeWithoutSof + frame.payload.size() + 2);
    out.push_back(kFrameSof);
    out.push_back(kFrameVersion);
    out.push_back(static_cast<uint8_t>(frame.type));
    append_u16_le(&out, frame.sequence);
    append_u16_le(&out, static_cast<uint16_t>(frame.payload.size()));
    out.insert(out.end(), frame.payload.begin(), frame.payload.end());

    const uint16_t crc = crc16_ccitt(out.data() + 1, out.size() - 1);
    append_u16_le(&out, crc);
    return out;
}

std::vector<uint8_t> make_onoff_payload(uint8_t endpoint_id, bool on)
{
    return {endpoint_id, static_cast<uint8_t>(on ? 1 : 0)};
}

bool parse_onoff_payload(const std::vector<uint8_t> &payload, OnOffPayload *out)
{
    if (payload.size() != 2) {
        return false;
    }
    if (out != nullptr) {
        out->endpoint_id = payload[0];
        out->on = payload[1] != 0;
    }
    return true;
}

std::vector<uint8_t> make_level_payload(uint8_t endpoint_id, bool on, uint8_t brightness)
{
    return {endpoint_id, static_cast<uint8_t>(on ? 1 : 0), brightness};
}

bool parse_level_payload(const std::vector<uint8_t> &payload, LevelPayload *out)
{
    if (payload.size() != 3) {
        return false;
    }
    if (out != nullptr) {
        out->endpoint_id = payload[0];
        out->on = payload[1] != 0;
        out->brightness = payload[2];
    }
    return true;
}

std::vector<uint8_t> make_endpoint_config_payload(const std::vector<Mapping> &mappings)
{
    std::vector<uint8_t> payload;
    payload.push_back(static_cast<uint8_t>(std::min<size_t>(mappings.size(), 240)));

    for (size_t i = 0; i < mappings.size() && i < 240; ++i) {
        const Mapping &mapping = mappings[i];
        const size_t name_size = std::min<size_t>(mapping.name.size(), 32);
        const size_t entity_size = std::min<size_t>(mapping.entity_id.size(), 96);

        payload.push_back(mapping.endpoint_id);
        payload.push_back(static_cast<uint8_t>(mapping.domain));
        payload.push_back(static_cast<uint8_t>(mapping.sensor_kind));
        payload.push_back(static_cast<uint8_t>(name_size));
        payload.push_back(static_cast<uint8_t>(entity_size));
        payload.insert(payload.end(), mapping.name.begin(), mapping.name.begin() + name_size);
        payload.insert(payload.end(), mapping.entity_id.begin(), mapping.entity_id.begin() + entity_size);
    }

    return payload;
}

bool parse_endpoint_config_payload(const std::vector<uint8_t> &payload, EndpointConfigPayload *out, std::string *error)
{
    if (payload.empty()) {
        if (error != nullptr) {
            *error = "empty endpoint config payload";
        }
        return false;
    }

    const uint8_t count = payload[0];
    size_t offset = 1;
    std::vector<Mapping> mappings;
    mappings.reserve(count);

    for (uint8_t i = 0; i < count; ++i) {
        if (offset + 5 > payload.size()) {
            if (error != nullptr) {
                *error = "truncated endpoint config header";
            }
            return false;
        }

        Mapping mapping;
        mapping.endpoint_id = payload[offset++];
        mapping.domain = static_cast<EntityDomain>(payload[offset++]);
        mapping.sensor_kind = static_cast<SensorKind>(payload[offset++]);
        const uint8_t name_size = payload[offset++];
        const uint8_t entity_size = payload[offset++];

        if (offset + name_size + entity_size > payload.size()) {
            if (error != nullptr) {
                *error = "truncated endpoint config strings";
            }
            return false;
        }

        mapping.name.assign(reinterpret_cast<const char *>(payload.data() + offset), name_size);
        offset += name_size;
        mapping.entity_id.assign(reinterpret_cast<const char *>(payload.data() + offset), entity_size);
        offset += entity_size;
        mappings.push_back(std::move(mapping));
    }

    if (offset != payload.size()) {
        if (error != nullptr) {
            *error = "endpoint config payload has trailing data";
        }
        return false;
    }

    const std::string validation_error = validate_mappings(mappings);
    if (!validation_error.empty()) {
        if (error != nullptr) {
            *error = validation_error;
        }
        return false;
    }

    if (out != nullptr) {
        out->mappings = std::move(mappings);
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

std::vector<uint8_t> make_status_payload(StatusCode code, std::string_view message)
{
    std::vector<uint8_t> payload;
    payload.reserve(2 + message.size());
    payload.push_back(static_cast<uint8_t>(code));
    payload.push_back(static_cast<uint8_t>(std::min<size_t>(message.size(), 255)));
    payload.insert(payload.end(), message.begin(), message.begin() + payload[1]);
    return payload;
}

bool parse_status_payload(const std::vector<uint8_t> &payload, StatusPayload *out)
{
    if (payload.size() < 2) {
        return false;
    }

    const size_t message_size = payload[1];
    if (payload.size() != 2 + message_size) {
        return false;
    }

    if (out != nullptr) {
        out->code = static_cast<StatusCode>(payload[0]);
        out->message.assign(reinterpret_cast<const char *>(payload.data() + 2), message_size);
    }
    return true;
}

FrameDecoder::FrameDecoder(size_t max_payload_size)
    : max_payload_size_(max_payload_size)
{
    buffer_.reserve(kMinimumFrameSize);
}

DecodeStatus FrameDecoder::push(uint8_t byte, Frame *out)
{
    if (buffer_.empty()) {
        if (byte != kFrameSof) {
            return DecodeStatus::NeedMore;
        }
        buffer_.push_back(byte);
        expected_size_ = 0;
        return DecodeStatus::NeedMore;
    }

    buffer_.push_back(byte);

    if (buffer_.size() == 1 + kHeaderSizeWithoutSof) {
        if (buffer_[1] != kFrameVersion) {
            reset();
            return DecodeStatus::ProtocolError;
        }

        const uint16_t payload_size = read_u16_le(buffer_, 5);
        if (payload_size > max_payload_size_) {
            reset();
            return DecodeStatus::ProtocolError;
        }
        expected_size_ = 1 + kHeaderSizeWithoutSof + payload_size + 2;
    }

    if (expected_size_ == 0 || buffer_.size() < expected_size_) {
        return DecodeStatus::NeedMore;
    }

    if (buffer_.size() > expected_size_) {
        reset();
        return DecodeStatus::ProtocolError;
    }

    const size_t crc_offset = expected_size_ - 2;
    const uint16_t expected_crc = read_u16_le(buffer_, crc_offset);
    const uint16_t actual_crc = crc16_ccitt(buffer_.data() + 1, crc_offset - 1);

    if (expected_crc != actual_crc) {
        reset();
        return DecodeStatus::CrcError;
    }

    if (out != nullptr) {
        const uint16_t payload_size = read_u16_le(buffer_, 5);
        out->type = static_cast<FrameType>(buffer_[2]);
        out->sequence = read_u16_le(buffer_, 3);
        out->payload.assign(buffer_.begin() + 7, buffer_.begin() + 7 + payload_size);
    }

    reset();
    return DecodeStatus::FrameReady;
}

void FrameDecoder::reset()
{
    buffer_.clear();
    expected_size_ = 0;
}

} // namespace zigbee_mirror
