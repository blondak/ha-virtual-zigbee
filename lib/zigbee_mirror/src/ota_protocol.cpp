#include "zigbee_mirror/ota_protocol.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace zigbee_mirror::ota_protocol {
namespace {

void append_u16_le(std::vector<uint8_t> *out, uint16_t value)
{
    out->push_back(static_cast<uint8_t>(value & 0xff));
    out->push_back(static_cast<uint8_t>((value >> 8) & 0xff));
}

void append_u32_le(std::vector<uint8_t> *out, uint32_t value)
{
    out->push_back(static_cast<uint8_t>(value & 0xff));
    out->push_back(static_cast<uint8_t>((value >> 8) & 0xff));
    out->push_back(static_cast<uint8_t>((value >> 16) & 0xff));
    out->push_back(static_cast<uint8_t>((value >> 24) & 0xff));
}

uint16_t read_u16_le(const std::vector<uint8_t> &data, size_t offset)
{
    return static_cast<uint16_t>(data[offset]) |
           static_cast<uint16_t>(static_cast<uint16_t>(data[offset + 1]) << 8);
}

uint32_t read_u32_le(const std::vector<uint8_t> &data, size_t offset)
{
    return static_cast<uint32_t>(data[offset]) |
           (static_cast<uint32_t>(data[offset + 1]) << 8) |
           (static_cast<uint32_t>(data[offset + 2]) << 16) |
           (static_cast<uint32_t>(data[offset + 3]) << 24);
}

void append_string(std::vector<uint8_t> *out, std::string_view value)
{
    const size_t size = std::min<size_t>(value.size(), 255);
    out->push_back(static_cast<uint8_t>(size));
    out->insert(out->end(), value.begin(), value.begin() + size);
}

bool read_string(const std::vector<uint8_t> &payload, size_t *offset, std::string *out)
{
    if (offset == nullptr || *offset >= payload.size()) {
        return false;
    }

    const size_t size = payload[*offset];
    ++(*offset);
    if (*offset + size > payload.size()) {
        return false;
    }

    if (out != nullptr) {
        out->assign(reinterpret_cast<const char *>(payload.data() + *offset), size);
    }
    *offset += size;
    return true;
}

void append_sha256(std::vector<uint8_t> *out, const uint8_t *sha256)
{
    if (sha256 == nullptr) {
        out->insert(out->end(), kSha256Size, 0);
        return;
    }

    out->insert(out->end(), sha256, sha256 + kSha256Size);
}

bool copy_sha256(const std::vector<uint8_t> &payload, size_t offset, std::array<uint8_t, kSha256Size> *out)
{
    if (offset + kSha256Size > payload.size()) {
        return false;
    }

    std::copy(payload.begin() + offset, payload.begin() + offset + kSha256Size, out->begin());
    return true;
}

} // namespace

const char *command_name(uint8_t command)
{
    switch (command) {
    case kCommandPing:
        return "ping";
    case kCommandInfo:
        return "info";
    case kCommandBegin:
        return "begin";
    case kCommandChunk:
        return "chunk";
    case kCommandEnd:
        return "end";
    case kCommandAbort:
        return "abort";
    case kCommandZigbeePair:
        return "zigbee_pair";
    case kCommandRestart:
        return "restart";
    case kCommandZigbeeScan:
        return "zigbee_scan";
    case kCommandZigbeeLeave:
        return "zigbee_leave";
    case kCommandZigbeeRejoin:
        return "zigbee_rejoin";
    default:
        return "unknown";
    }
}

bool is_zero_sha256(const uint8_t *sha256)
{
    if (sha256 == nullptr) {
        return true;
    }

    for (size_t i = 0; i < kSha256Size; ++i) {
        if (sha256[i] != 0) {
            return false;
        }
    }

    return true;
}

std::vector<uint8_t> make_ping_payload()
{
    return {kCommandPing};
}

std::vector<uint8_t> make_info_request_payload()
{
    return {kCommandInfo};
}

std::vector<uint8_t> make_info_response_payload(const InfoPayload &info)
{
    std::vector<uint8_t> payload;
    payload.reserve(1 + 1 + 4 + 1 + 4 + 4 +
                    info.firmware_name.size() +
                    info.firmware_version.size() +
                    info.build_timestamp.size() +
                    info.idf_version.size() +
                    info.zigbee_role.size() +
                    info.zigbee_last_signal_name.size() +
                    info.zigbee_last_status_name.size() +
                    info.zigbee_last_event.size() +
                    info.zigbee_scan_status_name.size() +
                    info.zigbee_scan_last_event.size() +
                    info.zigbee_scan_networks.size() * 14 +
                    info.zigbee_active_endpoints.size() +
                    56);
    payload.push_back(kCommandInfo);
    payload.push_back(kResultOk);
    append_u32_le(&payload, info.uptime_ms);
    payload.push_back(info.ota_active ? 1 : 0);
    append_u32_le(&payload, info.ota_written);
    append_u32_le(&payload, info.ota_expected_size);
    append_string(&payload, info.firmware_name);
    append_string(&payload, info.firmware_version);
    append_string(&payload, info.build_timestamp);
    append_string(&payload, info.idf_version);
    payload.push_back(info.endpoint_count);
    append_u32_le(&payload, info.endpoint_config_revision);
    append_string(&payload, info.zigbee_role);
    payload.push_back(info.zigbee_routing_enabled ? 1 : 0);
    payload.push_back(info.zigbee_started ? 1 : 0);
    payload.push_back(info.zigbee_joined ? 1 : 0);
    payload.push_back(info.zigbee_restart_required ? 1 : 0);
    payload.push_back(info.zigbee_waiting_for_config ? 1 : 0);
    payload.push_back(info.zigbee_endpoint_id);
    append_u32_le(&payload, info.zigbee_commands_received);
    payload.push_back(info.zigbee_pairing_requested ? 1 : 0);
    payload.push_back(info.zigbee_pairing_active ? 1 : 0);
    append_u16_le(&payload, info.zigbee_pairing_window_s);
    append_u16_le(&payload, info.zigbee_pairing_remaining_s);
    payload.push_back(info.zigbee_factory_new ? 1 : 0);
    append_u16_le(&payload, info.zigbee_pan_id);
    payload.push_back(info.zigbee_channel);
    append_u16_le(&payload, info.zigbee_short_address);
    append_u32_le(&payload, info.zigbee_last_signal);
    append_u32_le(&payload, info.zigbee_last_status);
    append_string(&payload, info.zigbee_last_signal_name);
    append_string(&payload, info.zigbee_last_status_name);
    append_string(&payload, info.zigbee_last_event);
    payload.push_back(info.zigbee_scan_active ? 1 : 0);
    append_u32_le(&payload, info.zigbee_scan_channel_mask);
    payload.push_back(info.zigbee_scan_duration);
    append_u32_le(&payload, info.zigbee_scan_started_ms);
    append_u32_le(&payload, info.zigbee_scan_completed_ms);
    append_u32_le(&payload, info.zigbee_scan_status);
    append_string(&payload, info.zigbee_scan_status_name);
    append_string(&payload, info.zigbee_scan_last_event);
    const size_t scan_count = std::min<size_t>(info.zigbee_scan_networks.size(), 255);
    payload.push_back(static_cast<uint8_t>(scan_count));
    for (size_t i = 0; i < scan_count; ++i) {
        const ZigbeeScanNetwork &network = info.zigbee_scan_networks[i];
        append_u16_le(&payload, network.pan_id);
        payload.insert(payload.end(), network.extended_pan_id.begin(), network.extended_pan_id.end());
        payload.push_back(network.channel);
        payload.push_back(network.permit_joining ? 1 : 0);
        payload.push_back(network.router_capacity ? 1 : 0);
        payload.push_back(network.end_device_capacity ? 1 : 0);
    }
    const size_t active_endpoint_count = std::min<size_t>(info.zigbee_active_endpoints.size(), 255);
    payload.push_back(static_cast<uint8_t>(active_endpoint_count));
    payload.insert(payload.end(),
                   info.zigbee_active_endpoints.begin(),
                   info.zigbee_active_endpoints.begin() + active_endpoint_count);
    return payload;
}

std::vector<uint8_t> make_begin_payload(uint32_t image_size, const uint8_t *sha256)
{
    std::vector<uint8_t> payload;
    payload.reserve(1 + sizeof(uint32_t) + kSha256Size);
    payload.push_back(kCommandBegin);
    append_u32_le(&payload, image_size);
    append_sha256(&payload, sha256);
    return payload;
}

std::vector<uint8_t> make_chunk_payload(uint32_t offset, const uint8_t *data, size_t size)
{
    std::vector<uint8_t> payload;
    const size_t clamped_size = std::min(size, kMaxChunkDataSize);
    payload.reserve(kChunkHeaderSize + clamped_size);
    payload.push_back(kCommandChunk);
    append_u32_le(&payload, offset);
    append_u16_le(&payload, static_cast<uint16_t>(clamped_size));
    if (data != nullptr && clamped_size > 0) {
        payload.insert(payload.end(), data, data + clamped_size);
    }
    return payload;
}

std::vector<uint8_t> make_end_payload(uint32_t image_size, const uint8_t *sha256)
{
    std::vector<uint8_t> payload;
    payload.reserve(1 + sizeof(uint32_t) + kSha256Size);
    payload.push_back(kCommandEnd);
    append_u32_le(&payload, image_size);
    append_sha256(&payload, sha256);
    return payload;
}

std::vector<uint8_t> make_abort_payload()
{
    return {kCommandAbort};
}

std::vector<uint8_t> make_zigbee_pair_payload(uint16_t window_seconds)
{
    std::vector<uint8_t> payload;
    payload.reserve(3);
    payload.push_back(kCommandZigbeePair);
    append_u16_le(&payload, window_seconds);
    return payload;
}

std::vector<uint8_t> make_restart_payload()
{
    return {kCommandRestart};
}

std::vector<uint8_t> make_zigbee_scan_payload(uint32_t channel_mask, uint8_t scan_duration)
{
    std::vector<uint8_t> payload;
    payload.reserve(6);
    payload.push_back(kCommandZigbeeScan);
    append_u32_le(&payload, channel_mask);
    payload.push_back(scan_duration);
    return payload;
}

std::vector<uint8_t> make_zigbee_leave_payload()
{
    return {kCommandZigbeeLeave};
}

std::vector<uint8_t> make_zigbee_rejoin_payload(uint16_t window_seconds)
{
    std::vector<uint8_t> payload;
    payload.reserve(3);
    payload.push_back(kCommandZigbeeRejoin);
    append_u16_le(&payload, window_seconds);
    return payload;
}

std::vector<uint8_t> make_ack_payload(uint8_t command, uint8_t result, uint32_t offset, std::string_view message)
{
    const size_t message_size = std::min<size_t>(message.size(), 255);
    std::vector<uint8_t> payload;
    payload.reserve(7 + message_size);
    payload.push_back(command);
    payload.push_back(result);
    append_u32_le(&payload, offset);
    payload.push_back(static_cast<uint8_t>(message_size));
    payload.insert(payload.end(), message.begin(), message.begin() + message_size);
    return payload;
}

bool parse_begin_payload(const std::vector<uint8_t> &payload, BeginPayload *out)
{
    if (payload.size() != 1 + sizeof(uint32_t) + kSha256Size || payload[0] != kCommandBegin) {
        return false;
    }

    if (out != nullptr) {
        out->image_size = read_u32_le(payload, 1);
        if (!copy_sha256(payload, 5, &out->sha256)) {
            return false;
        }
    }
    return true;
}

bool parse_chunk_payload(const std::vector<uint8_t> &payload, ChunkPayload *out)
{
    if (payload.size() < kChunkHeaderSize || payload[0] != kCommandChunk) {
        return false;
    }

    const uint16_t data_size = read_u16_le(payload, 5);
    if (data_size > kMaxChunkDataSize || payload.size() != kChunkHeaderSize + data_size) {
        return false;
    }

    if (out != nullptr) {
        out->offset = read_u32_le(payload, 1);
        out->data = data_size > 0 ? payload.data() + kChunkHeaderSize : nullptr;
        out->size = data_size;
    }
    return true;
}

bool parse_end_payload(const std::vector<uint8_t> &payload, EndPayload *out)
{
    if (payload.size() != 1 + sizeof(uint32_t) + kSha256Size || payload[0] != kCommandEnd) {
        return false;
    }

    if (out != nullptr) {
        out->image_size = read_u32_le(payload, 1);
        if (!copy_sha256(payload, 5, &out->sha256)) {
            return false;
        }
    }
    return true;
}

bool parse_ack_payload(const std::vector<uint8_t> &payload, AckPayload *out)
{
    if (payload.size() < 7) {
        return false;
    }

    const size_t message_size = payload[6];
    if (payload.size() != 7 + message_size) {
        return false;
    }

    if (out != nullptr) {
        out->command = payload[0];
        out->result = payload[1];
        out->offset = read_u32_le(payload, 2);
        out->message.assign(reinterpret_cast<const char *>(payload.data() + 7), message_size);
    }
    return true;
}

bool parse_info_response_payload(const std::vector<uint8_t> &payload, InfoPayload *out)
{
    if (payload.size() < 15 || payload[0] != kCommandInfo || payload[1] != kResultOk) {
        return false;
    }

    InfoPayload parsed;
    parsed.uptime_ms = read_u32_le(payload, 2);
    parsed.ota_active = payload[6] != 0;
    parsed.ota_written = read_u32_le(payload, 7);
    parsed.ota_expected_size = read_u32_le(payload, 11);

    size_t offset = 15;
    if (!read_string(payload, &offset, &parsed.firmware_name) ||
        !read_string(payload, &offset, &parsed.firmware_version) ||
        !read_string(payload, &offset, &parsed.build_timestamp) ||
        !read_string(payload, &offset, &parsed.idf_version)) {
        return false;
    }

    if (offset != payload.size()) {
        if (offset + 5 > payload.size()) {
            return false;
        }
        parsed.endpoint_count = payload[offset++];
        parsed.endpoint_config_revision = read_u32_le(payload, offset);
        offset += 4;
    }

    if (offset != payload.size()) {
        if (!read_string(payload, &offset, &parsed.zigbee_role) ||
            offset + 10 > payload.size()) {
            return false;
        }
        parsed.zigbee_routing_enabled = payload[offset++] != 0;
        parsed.zigbee_started = payload[offset++] != 0;
        parsed.zigbee_joined = payload[offset++] != 0;
        parsed.zigbee_restart_required = payload[offset++] != 0;
        parsed.zigbee_waiting_for_config = payload[offset++] != 0;
        parsed.zigbee_endpoint_id = payload[offset++];
        parsed.zigbee_commands_received = read_u32_le(payload, offset);
        offset += 4;
    }

    if (offset != payload.size()) {
        if (offset + 2 > payload.size()) {
            return false;
        }
        parsed.zigbee_pairing_requested = payload[offset++] != 0;
        parsed.zigbee_pairing_active = payload[offset++] != 0;
    }

    if (offset != payload.size()) {
        if (offset + 4 > payload.size()) {
            return false;
        }
        parsed.zigbee_pairing_window_s = read_u16_le(payload, offset);
        offset += 2;
        parsed.zigbee_pairing_remaining_s = read_u16_le(payload, offset);
        offset += 2;
    }

    if (offset != payload.size()) {
        if (offset + 14 > payload.size()) {
            return false;
        }
        parsed.zigbee_factory_new = payload[offset++] != 0;
        parsed.zigbee_pan_id = read_u16_le(payload, offset);
        offset += 2;
        parsed.zigbee_channel = payload[offset++];
        parsed.zigbee_short_address = read_u16_le(payload, offset);
        offset += 2;
        parsed.zigbee_last_signal = read_u32_le(payload, offset);
        offset += 4;
        parsed.zigbee_last_status = read_u32_le(payload, offset);
        offset += 4;
        if (!read_string(payload, &offset, &parsed.zigbee_last_signal_name) ||
            !read_string(payload, &offset, &parsed.zigbee_last_status_name) ||
            !read_string(payload, &offset, &parsed.zigbee_last_event)) {
            return false;
        }
    }

    if (offset != payload.size()) {
        if (offset + 18 > payload.size()) {
            return false;
        }
        parsed.zigbee_scan_active = payload[offset++] != 0;
        parsed.zigbee_scan_channel_mask = read_u32_le(payload, offset);
        offset += 4;
        parsed.zigbee_scan_duration = payload[offset++];
        parsed.zigbee_scan_started_ms = read_u32_le(payload, offset);
        offset += 4;
        parsed.zigbee_scan_completed_ms = read_u32_le(payload, offset);
        offset += 4;
        parsed.zigbee_scan_status = read_u32_le(payload, offset);
        offset += 4;
        if (!read_string(payload, &offset, &parsed.zigbee_scan_status_name) ||
            !read_string(payload, &offset, &parsed.zigbee_scan_last_event) ||
            offset >= payload.size()) {
            return false;
        }

        const size_t scan_count = payload[offset++];
        if (payload.size() - offset < scan_count * 14) {
            return false;
        }
        parsed.zigbee_scan_networks.clear();
        parsed.zigbee_scan_networks.reserve(scan_count);
        for (size_t i = 0; i < scan_count; ++i) {
            ZigbeeScanNetwork network;
            network.pan_id = read_u16_le(payload, offset);
            offset += 2;
            std::copy(payload.begin() + offset,
                      payload.begin() + offset + network.extended_pan_id.size(),
                      network.extended_pan_id.begin());
            offset += network.extended_pan_id.size();
            network.channel = payload[offset++];
            network.permit_joining = payload[offset++] != 0;
            network.router_capacity = payload[offset++] != 0;
            network.end_device_capacity = payload[offset++] != 0;
            parsed.zigbee_scan_networks.push_back(network);
        }
    }

    if (offset != payload.size()) {
        const size_t active_endpoint_count = payload[offset++];
        if (payload.size() - offset != active_endpoint_count) {
            return false;
        }
        parsed.zigbee_active_endpoints.assign(payload.begin() + offset,
                                              payload.begin() + offset + active_endpoint_count);
        offset += active_endpoint_count;
    }

    if (offset != payload.size()) {
        return false;
    }

    if (out != nullptr) {
        *out = std::move(parsed);
    }
    return true;
}

} // namespace zigbee_mirror::ota_protocol
