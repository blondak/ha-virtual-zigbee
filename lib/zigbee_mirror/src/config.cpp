#include "zigbee_mirror/config.h"

#include <cctype>
#include <cstdlib>
#include <sstream>
#include <string_view>

namespace zigbee_mirror {
namespace {

constexpr size_t kMaxHaCaCertPemLength = 3900;
constexpr size_t kMaxHaConnectAddressLength = 96;

bool valid_ha_tls_mode(const std::string &mode)
{
    return mode == "system" || mode == "custom_ca" || mode == "insecure";
}

bool valid_ha_websocket_tls_mode(const std::string &mode)
{
    return mode == "inherit" || valid_ha_tls_mode(mode);
}

bool valid_port_string(std::string_view port)
{
    if (port.empty() || port.size() > 5) {
        return false;
    }

    unsigned value = 0;
    for (char ch : port) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        value = value * 10 + static_cast<unsigned>(ch - '0');
    }
    return value > 0 && value <= 65535;
}

bool valid_ha_connect_address(const std::string &value)
{
    if (value.empty()) {
        return true;
    }
    if (value.find('/') != std::string::npos ||
        value.find('?') != std::string::npos ||
        value.find('#') != std::string::npos ||
        value.find('@') != std::string::npos) {
        return false;
    }
    for (char ch : value) {
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            return false;
        }
    }

    if (value.front() == '[') {
        const size_t host_end = value.find(']');
        if (host_end == std::string::npos || host_end == 1) {
            return false;
        }
        if (host_end + 1 == value.size()) {
            return true;
        }
        return value[host_end + 1] == ':' &&
               host_end + 2 < value.size() &&
               valid_port_string(std::string_view(value).substr(host_end + 2));
    }

    const size_t first_colon = value.find(':');
    const size_t last_colon = value.rfind(':');
    if (first_colon == std::string::npos) {
        return true;
    }
    if (first_colon == last_colon) {
        return first_colon > 0 &&
               first_colon + 1 < value.size() &&
               valid_port_string(std::string_view(value).substr(first_colon + 1));
    }
    return true;
}

struct JsonValue {
    enum class Type {
        Null,
        Bool,
        Number,
        String,
        Object,
        Array,
    };

    Type type = Type::Null;
    bool bool_value = false;
    double number_value = 0;
    std::string string_value;
    std::vector<std::pair<std::string, JsonValue>> object_value;
    std::vector<JsonValue> array_value;
};

void set_error(std::string *error, const std::string &message)
{
    if (error != nullptr) {
        *error = message;
    }
}

int hex_digit(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

void append_utf8(uint32_t codepoint, std::string *out)
{
    if (codepoint <= 0x7f) {
        out->push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7ff) {
        out->push_back(static_cast<char>(0xc0 | ((codepoint >> 6) & 0x1f)));
        out->push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else if (codepoint <= 0xffff) {
        out->push_back(static_cast<char>(0xe0 | ((codepoint >> 12) & 0x0f)));
        out->push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out->push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else {
        out->push_back(static_cast<char>(0xf0 | ((codepoint >> 18) & 0x07)));
        out->push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
        out->push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out->push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
}

class JsonParser {
public:
    explicit JsonParser(std::string_view input)
        : input_(input)
    {
    }

    bool parse(JsonValue *value, std::string *error)
    {
        skip_whitespace();
        if (!parse_value(value, error)) {
            return false;
        }
        skip_whitespace();
        if (pos_ != input_.size()) {
            set_error(error, "unexpected trailing JSON data");
            return false;
        }
        return true;
    }

private:
    void skip_whitespace()
    {
        while (pos_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[pos_]))) {
            ++pos_;
        }
    }

    bool consume(std::string_view token)
    {
        if (input_.substr(pos_, token.size()) != token) {
            return false;
        }
        pos_ += token.size();
        return true;
    }

    bool parse_value(JsonValue *value, std::string *error)
    {
        skip_whitespace();
        if (pos_ >= input_.size()) {
            set_error(error, "unexpected end of JSON");
            return false;
        }

        const char ch = input_[pos_];
        if (ch == '"') {
            value->type = JsonValue::Type::String;
            return parse_string(&value->string_value, error);
        }
        if (ch == '{') {
            return parse_object(value, error);
        }
        if (ch == '[') {
            return parse_array(value, error);
        }
        if (ch == 't') {
            if (!consume("true")) {
                set_error(error, "invalid JSON boolean");
                return false;
            }
            value->type = JsonValue::Type::Bool;
            value->bool_value = true;
            return true;
        }
        if (ch == 'f') {
            if (!consume("false")) {
                set_error(error, "invalid JSON boolean");
                return false;
            }
            value->type = JsonValue::Type::Bool;
            value->bool_value = false;
            return true;
        }
        if (ch == 'n') {
            if (!consume("null")) {
                set_error(error, "invalid JSON null");
                return false;
            }
            value->type = JsonValue::Type::Null;
            return true;
        }
        if (ch == '-' || (ch >= '0' && ch <= '9')) {
            return parse_number(value, error);
        }

        set_error(error, "invalid JSON value");
        return false;
    }

    bool parse_string(std::string *out, std::string *error)
    {
        if (pos_ >= input_.size() || input_[pos_] != '"') {
            set_error(error, "expected JSON string");
            return false;
        }

        ++pos_;
        out->clear();
        while (pos_ < input_.size()) {
            const char ch = input_[pos_++];
            if (ch == '"') {
                return true;
            }
            if (static_cast<unsigned char>(ch) < 0x20) {
                set_error(error, "JSON string contains a control character");
                return false;
            }
            if (ch != '\\') {
                out->push_back(ch);
                continue;
            }
            if (pos_ >= input_.size()) {
                set_error(error, "unterminated JSON escape");
                return false;
            }

            const char escaped = input_[pos_++];
            switch (escaped) {
            case '"':
            case '\\':
            case '/':
                out->push_back(escaped);
                break;
            case 'b':
                out->push_back('\b');
                break;
            case 'f':
                out->push_back('\f');
                break;
            case 'n':
                out->push_back('\n');
                break;
            case 'r':
                out->push_back('\r');
                break;
            case 't':
                out->push_back('\t');
                break;
            case 'u': {
                uint32_t codepoint = 0;
                for (int i = 0; i < 4; ++i) {
                    if (pos_ >= input_.size()) {
                        set_error(error, "unterminated unicode escape");
                        return false;
                    }
                    const int digit = hex_digit(input_[pos_++]);
                    if (digit < 0) {
                        set_error(error, "invalid unicode escape");
                        return false;
                    }
                    codepoint = (codepoint << 4) | static_cast<uint32_t>(digit);
                }
                append_utf8(codepoint, out);
                break;
            }
            default:
                set_error(error, "invalid JSON escape");
                return false;
            }
        }

        set_error(error, "unterminated JSON string");
        return false;
    }

    bool parse_number(JsonValue *value, std::string *error)
    {
        const size_t start = pos_;
        if (input_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= input_.size()) {
            set_error(error, "invalid JSON number");
            return false;
        }
        if (input_[pos_] == '0') {
            ++pos_;
        } else if (input_[pos_] >= '1' && input_[pos_] <= '9') {
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        } else {
            set_error(error, "invalid JSON number");
            return false;
        }
        if (pos_ < input_.size() && input_[pos_] == '.') {
            ++pos_;
            if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                set_error(error, "invalid JSON number");
                return false;
            }
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }
        if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                set_error(error, "invalid JSON number");
                return false;
            }
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }

        const std::string number(input_.substr(start, pos_ - start));
        char *end = nullptr;
        const double parsed = std::strtod(number.c_str(), &end);
        if (end == nullptr || *end != '\0') {
            set_error(error, "invalid JSON number");
            return false;
        }

        value->type = JsonValue::Type::Number;
        value->number_value = parsed;
        return true;
    }

    bool parse_object(JsonValue *value, std::string *error)
    {
        if (input_[pos_] != '{') {
            set_error(error, "expected JSON object");
            return false;
        }

        ++pos_;
        value->type = JsonValue::Type::Object;
        value->object_value.clear();
        skip_whitespace();
        if (pos_ < input_.size() && input_[pos_] == '}') {
            ++pos_;
            return true;
        }

        while (pos_ < input_.size()) {
            std::string key;
            if (!parse_string(&key, error)) {
                return false;
            }
            skip_whitespace();
            if (pos_ >= input_.size() || input_[pos_] != ':') {
                set_error(error, "expected ':' after JSON object key");
                return false;
            }
            ++pos_;
            JsonValue field;
            if (!parse_value(&field, error)) {
                return false;
            }
            value->object_value.push_back({std::move(key), std::move(field)});
            skip_whitespace();
            if (pos_ < input_.size() && input_[pos_] == '}') {
                ++pos_;
                return true;
            }
            if (pos_ >= input_.size() || input_[pos_] != ',') {
                set_error(error, "expected ',' or '}' in JSON object");
                return false;
            }
            ++pos_;
            skip_whitespace();
        }

        set_error(error, "unterminated JSON object");
        return false;
    }

    bool parse_array(JsonValue *value, std::string *error)
    {
        if (input_[pos_] != '[') {
            set_error(error, "expected JSON array");
            return false;
        }

        ++pos_;
        value->type = JsonValue::Type::Array;
        value->array_value.clear();
        skip_whitespace();
        if (pos_ < input_.size() && input_[pos_] == ']') {
            ++pos_;
            return true;
        }

        while (pos_ < input_.size()) {
            JsonValue item;
            if (!parse_value(&item, error)) {
                return false;
            }
            value->array_value.push_back(std::move(item));
            skip_whitespace();
            if (pos_ < input_.size() && input_[pos_] == ']') {
                ++pos_;
                return true;
            }
            if (pos_ >= input_.size() || input_[pos_] != ',') {
                set_error(error, "expected ',' or ']' in JSON array");
                return false;
            }
            ++pos_;
            skip_whitespace();
        }

        set_error(error, "unterminated JSON array");
        return false;
    }

    std::string_view input_;
    size_t pos_ = 0;
};

const JsonValue *object_field(const JsonValue &value, std::string_view key)
{
    if (value.type != JsonValue::Type::Object) {
        return nullptr;
    }

    for (const auto &field : value.object_value) {
        if (field.first == key) {
            return &field.second;
        }
    }
    return nullptr;
}

bool string_field(const JsonValue &object, std::string_view key, std::string *out, bool *present = nullptr)
{
    const JsonValue *field = object_field(object, key);
    if (field == nullptr) {
        if (present != nullptr) {
            *present = false;
        }
        return true;
    }
    if (present != nullptr) {
        *present = true;
    }
    if (field->type != JsonValue::Type::String) {
        return false;
    }
    *out = field->string_value;
    return true;
}

bool bool_field(const JsonValue &object, std::string_view key, bool *out, bool *present = nullptr)
{
    const JsonValue *field = object_field(object, key);
    if (field == nullptr) {
        if (present != nullptr) {
            *present = false;
        }
        return true;
    }
    if (present != nullptr) {
        *present = true;
    }
    if (field->type != JsonValue::Type::Bool) {
        return false;
    }
    *out = field->bool_value;
    return true;
}

bool integer_field(const JsonValue &object, std::string_view key, int *out, bool *present = nullptr)
{
    const JsonValue *field = object_field(object, key);
    if (field == nullptr) {
        if (present != nullptr) {
            *present = false;
        }
        return true;
    }
    if (present != nullptr) {
        *present = true;
    }
    if (field->type != JsonValue::Type::Number) {
        return false;
    }
    const int parsed = static_cast<int>(field->number_value);
    if (field->number_value != static_cast<double>(parsed)) {
        return false;
    }
    *out = parsed;
    return true;
}

bool mapping_from_json_value(const JsonValue &value, Mapping *mapping, std::string *error)
{
    if (value.type != JsonValue::Type::Object) {
        set_error(error, "mapping must be an object");
        return false;
    }

    int endpoint_id = 0;
    bool endpoint_present = false;
    if (!integer_field(value, "endpointId", &endpoint_id, &endpoint_present)) {
        set_error(error, "mapping endpointId must be an integer");
        return false;
    }
    if (!endpoint_present && !integer_field(value, "endpoint_id", &endpoint_id, &endpoint_present)) {
        set_error(error, "mapping endpoint_id must be an integer");
        return false;
    }
    if (!endpoint_present) {
        set_error(error, "mapping endpointId is required");
        return false;
    }

    std::string domain;
    bool domain_present = false;
    if (!string_field(value, "domain", &domain, &domain_present)) {
        set_error(error, "mapping domain must be a string");
        return false;
    }

    std::string sensor_kind;
    if (!string_field(value, "sensorKind", &sensor_kind)) {
        set_error(error, "mapping sensorKind must be a string");
        return false;
    }
    if (sensor_kind.empty() && !string_field(value, "sensor_kind", &sensor_kind)) {
        set_error(error, "mapping sensor_kind must be a string");
        return false;
    }

    std::string name;
    if (!string_field(value, "name", &name)) {
        set_error(error, "mapping name must be a string");
        return false;
    }

    std::string entity_id;
    bool entity_present = false;
    if (!string_field(value, "entityId", &entity_id, &entity_present)) {
        set_error(error, "mapping entityId must be a string");
        return false;
    }
    if (!entity_present && !string_field(value, "entity_id", &entity_id, &entity_present)) {
        set_error(error, "mapping entity_id must be a string");
        return false;
    }

    mapping->endpoint_id = endpoint_id >= 0 && endpoint_id <= 255 ? static_cast<uint8_t>(endpoint_id) : 0;
    mapping->entity_id = entity_id;
    mapping->domain = domain_present ? parse_entity_domain(domain) : domain_from_entity_id(entity_id);
    mapping->sensor_kind = sensor_kind.empty() ? SensorKind::Generic : parse_sensor_kind(sensor_kind);
    mapping->name = name.empty() ? entity_id : name;
    return true;
}

bool parse_json_root(const std::string &json, JsonValue *root, std::string *error)
{
    JsonParser parser(json);
    return parser.parse(root, error);
}

bool mappings_from_json_value(const JsonValue &value, std::vector<Mapping> *mappings, std::string *error)
{
    const JsonValue *array = &value;
    if (value.type == JsonValue::Type::Object) {
        array = object_field(value, "mappings");
        if (array == nullptr) {
            set_error(error, "mappings field is required");
            return false;
        }
    }

    if (array->type != JsonValue::Type::Array) {
        set_error(error, "mappings must be an array");
        return false;
    }

    std::vector<Mapping> parsed;
    parsed.reserve(array->array_value.size());
    for (const JsonValue &item : array->array_value) {
        Mapping mapping;
        if (!mapping_from_json_value(item, &mapping, error)) {
            return false;
        }
        parsed.push_back(std::move(mapping));
    }

    const std::string validation_error = validate_mappings(parsed);
    if (!validation_error.empty()) {
        set_error(error, validation_error);
        return false;
    }

    *mappings = std::move(parsed);
    return true;
}

} // namespace

std::string json_escape(const std::string &value)
{
    std::string out;
    out.reserve(value.size() + 8);

    for (const unsigned char c : value) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                constexpr char hex[] = "0123456789abcdef";
                out += "\\u00";
                out.push_back(hex[(c >> 4) & 0x0f]);
                out.push_back(hex[c & 0x0f]);
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }

    return out;
}

std::string mapping_to_json(const Mapping &mapping)
{
    std::ostringstream out;
    out << "{\"endpointId\":" << static_cast<unsigned>(mapping.endpoint_id)
        << ",\"domain\":\"" << to_string(mapping.domain) << "\""
        << ",\"sensorKind\":\"" << to_string(mapping.sensor_kind) << "\""
        << ",\"name\":\"" << json_escape(mapping.name) << "\""
        << ",\"entityId\":\"" << json_escape(mapping.entity_id) << "\""
        << "}";
    return out.str();
}

std::string mappings_to_json(const std::vector<Mapping> &mappings)
{
    std::ostringstream out;
    out << '[';

    for (size_t i = 0; i < mappings.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        out << mapping_to_json(mappings[i]);
    }

    out << ']';
    return out.str();
}

std::string config_to_redacted_json(const BridgeConfig &config)
{
    std::ostringstream out;
    out << "{\"deviceName\":\"" << json_escape(config.device_name) << "\""
        << ",\"setupCompleted\":" << (config.setup_completed ? "true" : "false")
        << ",\"ha\":{\"url\":\"" << json_escape(config.home_assistant.url) << "\""
        << ",\"connectAddress\":\"" << json_escape(config.home_assistant.connect_address) << "\""
        << ",\"tokenConfigured\":"
        << ((config.home_assistant.token_configured || !config.home_assistant.token.empty()) ? "true" : "false")
        << ",\"tlsMode\":\"" << json_escape(config.home_assistant.tls_mode) << "\""
        << ",\"webSocketTlsMode\":\"" << json_escape(config.home_assistant.websocket_tls_mode) << "\""
        << ",\"caCertConfigured\":"
        << ((config.home_assistant.ca_cert_configured || !config.home_assistant.ca_cert_pem.empty()) ? "true" : "false")
        << ",\"caCertBytes\":" << config.home_assistant.ca_cert_pem.size()
        << ",\"skipCertCommonNameCheck\":"
        << (config.home_assistant.skip_cert_common_name_check ? "true" : "false")
        << "}"
        << ",\"mappings\":" << mappings_to_json(config.mappings)
        << "}";
    return out.str();
}

std::string config_to_backup_json(const BridgeConfig &config)
{
    std::ostringstream out;
    out << "{\"deviceName\":\"" << json_escape(config.device_name) << "\""
        << ",\"setupCompleted\":" << (config.setup_completed ? "true" : "false")
        << ",\"ha\":{\"url\":\"" << json_escape(config.home_assistant.url) << "\""
        << ",\"connectAddress\":\"" << json_escape(config.home_assistant.connect_address) << "\""
        << ",\"token\":\"" << json_escape(config.home_assistant.token) << "\""
        << ",\"tokenConfigured\":"
        << ((config.home_assistant.token_configured || !config.home_assistant.token.empty()) ? "true" : "false")
        << ",\"tlsMode\":\"" << json_escape(config.home_assistant.tls_mode) << "\""
        << ",\"webSocketTlsMode\":\"" << json_escape(config.home_assistant.websocket_tls_mode) << "\""
        << ",\"caCertPem\":\"" << json_escape(config.home_assistant.ca_cert_pem) << "\""
        << ",\"caCertConfigured\":"
        << ((config.home_assistant.ca_cert_configured || !config.home_assistant.ca_cert_pem.empty()) ? "true" : "false")
        << ",\"skipCertCommonNameCheck\":"
        << (config.home_assistant.skip_cert_common_name_check ? "true" : "false")
        << "}"
        << ",\"mappings\":" << mappings_to_json(config.mappings)
        << "}";
    return out.str();
}

bool setup_required(const BridgeConfig &config)
{
    const bool token_configured = config.home_assistant.token_configured ||
                                  !config.home_assistant.token.empty();
    return !config.setup_completed || config.home_assistant.url.empty() || !token_configured;
}

bool apply_bridge_config_json(const std::string &json, BridgeConfig *config, std::string *error)
{
    if (config == nullptr) {
        set_error(error, "config output is null");
        return false;
    }

    JsonValue root;
    if (!parse_json_root(json, &root, error)) {
        return false;
    }
    if (root.type != JsonValue::Type::Object) {
        set_error(error, "config must be an object");
        return false;
    }

    std::string device_name;
    bool device_name_present = false;
    if (!string_field(root, "deviceName", &device_name, &device_name_present)) {
        set_error(error, "deviceName must be a string");
        return false;
    }
    if (device_name_present) {
        config->device_name = device_name;
    }

    bool setup_completed = false;
    bool setup_completed_present = false;
    if (!bool_field(root, "setupCompleted", &setup_completed, &setup_completed_present)) {
        set_error(error, "setupCompleted must be a boolean");
        return false;
    }
    if (setup_completed_present) {
        config->setup_completed = setup_completed;
    }

    const JsonValue *ha = object_field(root, "ha");
    if (ha != nullptr) {
        if (ha->type != JsonValue::Type::Object) {
            set_error(error, "ha must be an object");
            return false;
        }

        std::string url;
        bool url_present = false;
        if (!string_field(*ha, "url", &url, &url_present)) {
            set_error(error, "ha.url must be a string");
            return false;
        }
        if (url_present) {
            config->home_assistant.url = url;
        }

        std::string connect_address;
        bool connect_address_present = false;
        if (!string_field(*ha, "connectAddress", &connect_address, &connect_address_present)) {
            set_error(error, "ha.connectAddress must be a string");
            return false;
        }
        if (!connect_address_present && !string_field(*ha, "connect_address", &connect_address, &connect_address_present)) {
            set_error(error, "ha.connect_address must be a string");
            return false;
        }
        if (connect_address_present) {
            config->home_assistant.connect_address = connect_address;
        }

        std::string token;
        bool token_present = false;
        if (!string_field(*ha, "token", &token, &token_present)) {
            set_error(error, "ha.token must be a string");
            return false;
        }
        if (token_present) {
            config->home_assistant.token = token;
            config->home_assistant.token_configured = !token.empty();
        }

        bool token_configured = false;
        bool token_configured_present = false;
        if (!bool_field(*ha, "tokenConfigured", &token_configured, &token_configured_present)) {
            set_error(error, "ha.tokenConfigured must be a boolean");
            return false;
        }
        if (token_configured_present && !token_configured) {
            config->home_assistant.token.clear();
            config->home_assistant.token_configured = false;
        }

        std::string tls_mode;
        bool tls_mode_present = false;
        if (!string_field(*ha, "tlsMode", &tls_mode, &tls_mode_present)) {
            set_error(error, "ha.tlsMode must be a string");
            return false;
        }
        if (!tls_mode_present && !string_field(*ha, "tls_mode", &tls_mode, &tls_mode_present)) {
            set_error(error, "ha.tls_mode must be a string");
            return false;
        }
        if (tls_mode_present) {
            config->home_assistant.tls_mode = tls_mode.empty() ? "system" : tls_mode;
        }

        std::string websocket_tls_mode;
        bool websocket_tls_mode_present = false;
        if (!string_field(*ha, "webSocketTlsMode", &websocket_tls_mode, &websocket_tls_mode_present)) {
            set_error(error, "ha.webSocketTlsMode must be a string");
            return false;
        }
        if (!websocket_tls_mode_present &&
            !string_field(*ha, "websocketTlsMode", &websocket_tls_mode, &websocket_tls_mode_present)) {
            set_error(error, "ha.websocketTlsMode must be a string");
            return false;
        }
        if (!websocket_tls_mode_present &&
            !string_field(*ha, "websocket_tls_mode", &websocket_tls_mode, &websocket_tls_mode_present)) {
            set_error(error, "ha.websocket_tls_mode must be a string");
            return false;
        }
        if (websocket_tls_mode_present) {
            config->home_assistant.websocket_tls_mode = websocket_tls_mode.empty() ? "inherit" : websocket_tls_mode;
        }

        std::string ca_cert_pem;
        bool ca_cert_present = false;
        if (!string_field(*ha, "caCertPem", &ca_cert_pem, &ca_cert_present)) {
            set_error(error, "ha.caCertPem must be a string");
            return false;
        }
        if (!ca_cert_present && !string_field(*ha, "ca_cert_pem", &ca_cert_pem, &ca_cert_present)) {
            set_error(error, "ha.ca_cert_pem must be a string");
            return false;
        }
        if (ca_cert_present) {
            config->home_assistant.ca_cert_pem = ca_cert_pem;
            config->home_assistant.ca_cert_configured = !ca_cert_pem.empty();
        }

        bool ca_cert_configured = false;
        bool ca_cert_configured_present = false;
        if (!bool_field(*ha, "caCertConfigured", &ca_cert_configured, &ca_cert_configured_present)) {
            set_error(error, "ha.caCertConfigured must be a boolean");
            return false;
        }
        if (!ca_cert_configured_present &&
            !bool_field(*ha, "ca_cert_configured", &ca_cert_configured, &ca_cert_configured_present)) {
            set_error(error, "ha.ca_cert_configured must be a boolean");
            return false;
        }
        if (ca_cert_configured_present && !ca_cert_configured) {
            config->home_assistant.ca_cert_pem.clear();
            config->home_assistant.ca_cert_configured = false;
        }

        bool skip_cert_common_name_check = false;
        bool skip_cert_common_name_check_present = false;
        if (!bool_field(*ha, "skipCertCommonNameCheck", &skip_cert_common_name_check, &skip_cert_common_name_check_present)) {
            set_error(error, "ha.skipCertCommonNameCheck must be a boolean");
            return false;
        }
        if (!skip_cert_common_name_check_present &&
            !bool_field(*ha, "skip_cert_common_name_check", &skip_cert_common_name_check, &skip_cert_common_name_check_present)) {
            set_error(error, "ha.skip_cert_common_name_check must be a boolean");
            return false;
        }
        if (skip_cert_common_name_check_present) {
            config->home_assistant.skip_cert_common_name_check = skip_cert_common_name_check;
        }
    }

    const JsonValue *mappings = object_field(root, "mappings");
    if (mappings != nullptr) {
        std::vector<Mapping> parsed;
        if (!mappings_from_json_value(*mappings, &parsed, error)) {
            return false;
        }
        config->mappings = std::move(parsed);
    }

    if (config->device_name.empty() || config->device_name.size() > 32) {
        set_error(error, "deviceName must be 1..32 characters");
        return false;
    }
    if (config->home_assistant.url.size() > 160) {
        set_error(error, "ha.url must be 160 characters or less");
        return false;
    }
    if (config->home_assistant.connect_address.size() > kMaxHaConnectAddressLength) {
        set_error(error, "ha.connectAddress must be 96 characters or less");
        return false;
    }
    if (!valid_ha_connect_address(config->home_assistant.connect_address)) {
        set_error(error, "ha.connectAddress must be an address or hostname with optional port and without scheme or path");
        return false;
    }
    if (config->home_assistant.token.size() > 512) {
        set_error(error, "ha.token must be 512 characters or less");
        return false;
    }
    if (config->home_assistant.tls_mode.empty()) {
        config->home_assistant.tls_mode = "system";
    }
    if (config->home_assistant.websocket_tls_mode.empty()) {
        config->home_assistant.websocket_tls_mode = "inherit";
    }
    if (!valid_ha_tls_mode(config->home_assistant.tls_mode)) {
        set_error(error, "ha.tlsMode must be system, custom_ca, or insecure");
        return false;
    }
    if (!valid_ha_websocket_tls_mode(config->home_assistant.websocket_tls_mode)) {
        set_error(error, "ha.webSocketTlsMode must be inherit, system, custom_ca, or insecure");
        return false;
    }
    if (config->home_assistant.ca_cert_pem.size() > kMaxHaCaCertPemLength) {
        set_error(error, "ha.caCertPem must be 3900 characters or less");
        return false;
    }
    if (config->home_assistant.tls_mode == "custom_ca" && config->home_assistant.ca_cert_pem.empty()) {
        set_error(error, "ha.caCertPem is required when ha.tlsMode is custom_ca");
        return false;
    }
    if (config->home_assistant.websocket_tls_mode == "custom_ca" && config->home_assistant.ca_cert_pem.empty()) {
        set_error(error, "ha.caCertPem is required when ha.webSocketTlsMode is custom_ca");
        return false;
    }

    const std::string validation_error = validate_mappings(config->mappings);
    if (!validation_error.empty()) {
        set_error(error, validation_error);
        return false;
    }

    return true;
}

bool parse_mappings_json(const std::string &json, std::vector<Mapping> *mappings, std::string *error)
{
    if (mappings == nullptr) {
        set_error(error, "mappings output is null");
        return false;
    }

    JsonValue root;
    if (!parse_json_root(json, &root, error)) {
        return false;
    }

    return mappings_from_json_value(root, mappings, error);
}

} // namespace zigbee_mirror
