#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace zigbee_mirror {

enum class UpdateChannel : uint8_t {
    Stable,
    Beta,
};

struct UpdateArtifact {
    std::string version;
    std::string url;
    size_t size = 0;
    std::string sha256;
};

struct UpdateManifest {
    uint32_t schema_version = 0;
    UpdateChannel channel = UpdateChannel::Stable;
    std::string bundle_version;
    std::string commit;
    std::string published_at;
    uint32_t protocol_version = 0;
    std::string release_notes;
    UpdateArtifact p4;
    UpdateArtifact h2;
};

const char *update_channel_name(UpdateChannel channel);
bool parse_update_channel(std::string_view value, UpdateChannel *channel);
bool parse_update_manifest_payload(std::string_view payload,
                                   UpdateChannel expected_channel,
                                   UpdateManifest *manifest,
                                   std::string *error = nullptr);
int compare_firmware_versions(std::string_view left, std::string_view right);
bool update_version_is_newer(std::string_view available, std::string_view current);

} // namespace zigbee_mirror
