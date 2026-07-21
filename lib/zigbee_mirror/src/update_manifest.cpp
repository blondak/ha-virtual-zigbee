#include "zigbee_mirror/update_manifest.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <vector>

#include "zigbee_mirror/json.h"

namespace zigbee_mirror {
namespace {

constexpr uint32_t kSupportedSchemaVersion = 1;
constexpr uint32_t kSupportedProtocolVersion = 1;

void set_error(std::string *error, const std::string &message)
{
    if (error != nullptr) {
        *error = message;
    }
}

bool required_string(const json::Value &object, std::string_view key, std::string *out, std::string *error)
{
    bool present = false;
    if (!json::string_field(object, key, out, &present) || !present || out->empty()) {
        set_error(error, "manifest field '" + std::string(key) + "' must be a non-empty string");
        return false;
    }
    return true;
}

bool required_uint32(const json::Value &object, std::string_view key, uint32_t *out, std::string *error)
{
    double value = 0;
    bool present = false;
    if (!json::number_field(object, key, &value, &present) || !present ||
        value < 0 || value > std::numeric_limits<uint32_t>::max() || std::floor(value) != value) {
        set_error(error, "manifest field '" + std::string(key) + "' must be an unsigned integer");
        return false;
    }
    *out = static_cast<uint32_t>(value);
    return true;
}

bool valid_sha256(std::string_view value)
{
    return value.size() == 64 &&
           std::all_of(value.begin(), value.end(), [](char ch) {
               return std::isxdigit(static_cast<unsigned char>(ch)) != 0;
           });
}

bool parse_artifact(const json::Value &root,
                    std::string_view key,
                    UpdateArtifact *artifact,
                    std::string *error)
{
    const json::Value *value = json::field(root, key);
    if (value == nullptr || value->type != json::Value::Type::Object) {
        set_error(error, "manifest field '" + std::string(key) + "' must be an object");
        return false;
    }

    uint32_t size = 0;
    if (!required_string(*value, "version", &artifact->version, error) ||
        !required_string(*value, "url", &artifact->url, error) ||
        !required_uint32(*value, "size", &size, error) ||
        !required_string(*value, "sha256", &artifact->sha256, error)) {
        return false;
    }
    artifact->size = size;

    if (artifact->url.rfind("https://", 0) != 0) {
        set_error(error, "manifest artifact URLs must use HTTPS");
        return false;
    }
    if (artifact->size == 0) {
        set_error(error, "manifest artifact size must be greater than zero");
        return false;
    }
    if (!valid_sha256(artifact->sha256)) {
        set_error(error, "manifest artifact SHA-256 must contain 64 hexadecimal characters");
        return false;
    }
    std::transform(artifact->sha256.begin(), artifact->sha256.end(), artifact->sha256.begin(), [](char ch) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    });
    return true;
}

struct VersionIdentifier {
    bool numeric = false;
    uint64_t number = 0;
    std::string text;
};

struct ParsedVersion {
    bool valid = false;
    uint64_t major = 0;
    uint64_t minor = 0;
    uint64_t patch = 0;
    std::vector<VersionIdentifier> prerelease;
};

bool parse_uint(std::string_view value, uint64_t *out)
{
    if (value.empty()) {
        return false;
    }
    uint64_t result = 0;
    for (char ch : value) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        const uint64_t digit = static_cast<uint64_t>(ch - '0');
        if (result > (std::numeric_limits<uint64_t>::max() - digit) / 10) {
            return false;
        }
        result = result * 10 + digit;
    }
    *out = result;
    return true;
}

ParsedVersion parse_version(std::string_view input)
{
    ParsedVersion result;
    if (!input.empty() && input.front() == 'v') {
        input.remove_prefix(1);
    }
    const size_t build = input.find('+');
    if (build != std::string_view::npos) {
        input = input.substr(0, build);
    }
    const size_t dash = input.find('-');
    const std::string_view core = input.substr(0, dash);
    const std::string_view prerelease = dash == std::string_view::npos ? std::string_view() : input.substr(dash + 1);

    const size_t first_dot = core.find('.');
    const size_t second_dot = first_dot == std::string_view::npos ? std::string_view::npos : core.find('.', first_dot + 1);
    if (first_dot == std::string_view::npos || second_dot == std::string_view::npos ||
        core.find('.', second_dot + 1) != std::string_view::npos ||
        !parse_uint(core.substr(0, first_dot), &result.major) ||
        !parse_uint(core.substr(first_dot + 1, second_dot - first_dot - 1), &result.minor) ||
        !parse_uint(core.substr(second_dot + 1), &result.patch)) {
        return result;
    }

    if (dash != std::string_view::npos) {
        if (prerelease.empty()) {
            return result;
        }
        size_t start = 0;
        while (start <= prerelease.size()) {
            const size_t dot = prerelease.find('.', start);
            const std::string_view part = prerelease.substr(start, dot == std::string_view::npos ? prerelease.size() - start : dot - start);
            if (part.empty()) {
                return ParsedVersion{};
            }
            VersionIdentifier identifier;
            identifier.text.assign(part);
            identifier.numeric = parse_uint(part, &identifier.number);
            result.prerelease.push_back(std::move(identifier));
            if (dot == std::string_view::npos) {
                break;
            }
            start = dot + 1;
        }
    }
    result.valid = true;
    return result;
}

int compare_uint(uint64_t left, uint64_t right)
{
    return left < right ? -1 : left > right ? 1 : 0;
}

} // namespace

const char *update_channel_name(UpdateChannel channel)
{
    return channel == UpdateChannel::Beta ? "beta" : "stable";
}

bool parse_update_channel(std::string_view value, UpdateChannel *channel)
{
    if (channel == nullptr) {
        return false;
    }
    if (value == "stable") {
        *channel = UpdateChannel::Stable;
        return true;
    }
    if (value == "beta") {
        *channel = UpdateChannel::Beta;
        return true;
    }
    return false;
}

bool parse_update_manifest_payload(std::string_view payload,
                                   UpdateChannel expected_channel,
                                   UpdateManifest *manifest,
                                   std::string *error)
{
    if (manifest == nullptr) {
        set_error(error, "manifest output is required");
        return false;
    }

    json::Value root;
    if (!json::parse(payload, &root, error) || root.type != json::Value::Type::Object) {
        set_error(error, "update manifest payload must be a JSON object");
        return false;
    }

    UpdateManifest parsed;
    std::string channel;
    if (!required_uint32(root, "schemaVersion", &parsed.schema_version, error) ||
        !required_string(root, "channel", &channel, error) ||
        !required_string(root, "bundleVersion", &parsed.bundle_version, error) ||
        !required_string(root, "commit", &parsed.commit, error) ||
        !required_string(root, "publishedAt", &parsed.published_at, error) ||
        !required_uint32(root, "protocolVersion", &parsed.protocol_version, error)) {
        return false;
    }

    bool notes_present = false;
    if (!json::string_field(root, "releaseNotes", &parsed.release_notes, &notes_present)) {
        set_error(error, "manifest field 'releaseNotes' must be a string");
        return false;
    }
    if (!parse_update_channel(channel, &parsed.channel)) {
        set_error(error, "manifest channel is not supported");
        return false;
    }
    if (parsed.schema_version != kSupportedSchemaVersion || parsed.protocol_version != kSupportedProtocolVersion) {
        set_error(error, "manifest schema or protocol version is not supported");
        return false;
    }
    if (parsed.channel != expected_channel) {
        set_error(error, "manifest channel does not match the selected update channel");
        return false;
    }
    if (parsed.channel == UpdateChannel::Stable && parsed.bundle_version.find('-') != std::string::npos) {
        set_error(error, "stable channel cannot publish a prerelease version");
        return false;
    }
    if (!parse_artifact(root, "p4", &parsed.p4, error) || !parse_artifact(root, "h2", &parsed.h2, error)) {
        return false;
    }
    if (parsed.p4.version != parsed.bundle_version || parsed.h2.version != parsed.bundle_version) {
        set_error(error, "P4 and H2 artifact versions must match the bundle version");
        return false;
    }

    *manifest = std::move(parsed);
    return true;
}

int compare_firmware_versions(std::string_view left, std::string_view right)
{
    const ParsedVersion a = parse_version(left);
    const ParsedVersion b = parse_version(right);
    if (!a.valid || !b.valid) {
        const int lexical = left.compare(right);
        return lexical < 0 ? -1 : lexical > 0 ? 1 : 0;
    }

    for (const auto pair : {std::pair<uint64_t, uint64_t>{a.major, b.major},
                            {a.minor, b.minor},
                            {a.patch, b.patch}}) {
        const int comparison = compare_uint(pair.first, pair.second);
        if (comparison != 0) {
            return comparison;
        }
    }

    if (a.prerelease.empty() != b.prerelease.empty()) {
        return a.prerelease.empty() ? 1 : -1;
    }
    const size_t common = std::min(a.prerelease.size(), b.prerelease.size());
    for (size_t i = 0; i < common; ++i) {
        const VersionIdentifier &x = a.prerelease[i];
        const VersionIdentifier &y = b.prerelease[i];
        if (x.numeric && y.numeric) {
            const int comparison = compare_uint(x.number, y.number);
            if (comparison != 0) {
                return comparison;
            }
        } else if (x.numeric != y.numeric) {
            return x.numeric ? -1 : 1;
        } else if (x.text != y.text) {
            return x.text < y.text ? -1 : 1;
        }
    }
    return compare_uint(a.prerelease.size(), b.prerelease.size());
}

bool update_version_is_newer(std::string_view available, std::string_view current)
{
    return compare_firmware_versions(available, current) > 0;
}

} // namespace zigbee_mirror
