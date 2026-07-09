#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace zigbee_mirror::ota_protocol {

constexpr uint8_t kCommandPing = 0x01;
constexpr uint8_t kCommandInfo = 0x02;
constexpr uint8_t kCommandBegin = 0x20;
constexpr uint8_t kCommandChunk = 0x21;
constexpr uint8_t kCommandEnd = 0x22;
constexpr uint8_t kCommandAbort = 0x23;
constexpr uint8_t kCommandZigbeePair = 0x30;
constexpr uint8_t kCommandRestart = 0x31;
constexpr uint8_t kCommandZigbeeScan = 0x32;
constexpr uint8_t kCommandZigbeeLeave = 0x33;
constexpr uint8_t kCommandZigbeeRejoin = 0x34;

constexpr uint16_t kZigbeePairMinWindowSeconds = 15;
constexpr uint16_t kZigbeePairDefaultWindowSeconds = 180;
constexpr uint16_t kZigbeePairMaxWindowSeconds = 240;

constexpr uint8_t kResultOk = 0x00;
constexpr uint8_t kResultError = 0x01;

constexpr size_t kSha256Size = 32;
constexpr size_t kMaxChunkDataSize = 1024;
constexpr size_t kChunkHeaderSize = 7;

struct BeginPayload {
    uint32_t image_size = 0;
    std::array<uint8_t, kSha256Size> sha256 = {};
};

struct ChunkPayload {
    uint32_t offset = 0;
    const uint8_t *data = nullptr;
    size_t size = 0;
};

struct EndPayload {
    uint32_t image_size = 0;
    std::array<uint8_t, kSha256Size> sha256 = {};
};

struct AckPayload {
    uint8_t command = 0;
    uint8_t result = kResultError;
    uint32_t offset = 0;
    std::string message;
};

struct ZigbeeScanNetwork {
    uint16_t pan_id = 0;
    std::array<uint8_t, 8> extended_pan_id = {};
    uint8_t channel = 0;
    bool permit_joining = false;
    bool router_capacity = false;
    bool end_device_capacity = false;
};

struct InfoPayload {
    uint32_t uptime_ms = 0;
    bool ota_active = false;
    uint32_t ota_written = 0;
    uint32_t ota_expected_size = 0;
    std::string firmware_name;
    std::string firmware_version;
    std::string build_timestamp;
    std::string idf_version;
    uint8_t endpoint_count = 0;
    uint32_t endpoint_config_revision = 0;
    std::string zigbee_role;
    bool zigbee_routing_enabled = false;
    bool zigbee_started = false;
    bool zigbee_joined = false;
    bool zigbee_restart_required = false;
    bool zigbee_waiting_for_config = false;
    uint8_t zigbee_endpoint_id = 0;
    std::vector<uint8_t> zigbee_active_endpoints;
    uint32_t zigbee_commands_received = 0;
    bool zigbee_pairing_requested = false;
    bool zigbee_pairing_active = false;
    uint16_t zigbee_pairing_window_s = 0;
    uint16_t zigbee_pairing_remaining_s = 0;
    bool zigbee_factory_new = false;
    uint16_t zigbee_pan_id = 0;
    uint8_t zigbee_channel = 0;
    uint16_t zigbee_short_address = 0;
    uint32_t zigbee_last_signal = 0;
    uint32_t zigbee_last_status = 0;
    std::string zigbee_last_signal_name;
    std::string zigbee_last_status_name;
    std::string zigbee_last_event;
    bool zigbee_scan_active = false;
    uint32_t zigbee_scan_channel_mask = 0;
    uint8_t zigbee_scan_duration = 0;
    uint32_t zigbee_scan_started_ms = 0;
    uint32_t zigbee_scan_completed_ms = 0;
    uint32_t zigbee_scan_status = 0;
    std::string zigbee_scan_status_name;
    std::string zigbee_scan_last_event;
    std::vector<ZigbeeScanNetwork> zigbee_scan_networks;
};

const char *command_name(uint8_t command);
bool is_zero_sha256(const uint8_t *sha256);

std::vector<uint8_t> make_ping_payload();
std::vector<uint8_t> make_info_request_payload();
std::vector<uint8_t> make_info_response_payload(const InfoPayload &info);
std::vector<uint8_t> make_begin_payload(uint32_t image_size, const uint8_t *sha256);
std::vector<uint8_t> make_chunk_payload(uint32_t offset, const uint8_t *data, size_t size);
std::vector<uint8_t> make_end_payload(uint32_t image_size, const uint8_t *sha256);
std::vector<uint8_t> make_abort_payload();
std::vector<uint8_t> make_zigbee_pair_payload(uint16_t window_seconds = kZigbeePairDefaultWindowSeconds);
std::vector<uint8_t> make_restart_payload();
std::vector<uint8_t> make_zigbee_scan_payload(uint32_t channel_mask, uint8_t scan_duration);
std::vector<uint8_t> make_zigbee_leave_payload();
std::vector<uint8_t> make_zigbee_rejoin_payload(uint16_t window_seconds = kZigbeePairDefaultWindowSeconds);
std::vector<uint8_t> make_ack_payload(uint8_t command, uint8_t result, uint32_t offset, std::string_view message);

bool parse_begin_payload(const std::vector<uint8_t> &payload, BeginPayload *out);
bool parse_chunk_payload(const std::vector<uint8_t> &payload, ChunkPayload *out);
bool parse_end_payload(const std::vector<uint8_t> &payload, EndPayload *out);
bool parse_ack_payload(const std::vector<uint8_t> &payload, AckPayload *out);
bool parse_info_response_payload(const std::vector<uint8_t> &payload, InfoPayload *out);

} // namespace zigbee_mirror::ota_protocol
