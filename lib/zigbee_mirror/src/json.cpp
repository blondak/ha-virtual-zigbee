#include "zigbee_mirror/json.h"

#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace zigbee_mirror::json {
namespace {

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

class Parser {
public:
    explicit Parser(std::string_view input)
        : input_(input)
    {
    }

    bool parse_root(Value *value, std::string *error)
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

    bool parse_value(Value *value, std::string *error)
    {
        skip_whitespace();
        if (pos_ >= input_.size()) {
            set_error(error, "unexpected end of JSON");
            return false;
        }

        const char ch = input_[pos_];
        if (ch == '"') {
            value->type = Value::Type::String;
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
            value->type = Value::Type::Bool;
            value->bool_value = true;
            return true;
        }
        if (ch == 'f') {
            if (!consume("false")) {
                set_error(error, "invalid JSON boolean");
                return false;
            }
            value->type = Value::Type::Bool;
            value->bool_value = false;
            return true;
        }
        if (ch == 'n') {
            if (!consume("null")) {
                set_error(error, "invalid JSON null");
                return false;
            }
            value->type = Value::Type::Null;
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

    bool parse_number(Value *value, std::string *error)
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

        value->type = Value::Type::Number;
        value->number_value = parsed;
        return true;
    }

    bool parse_object(Value *value, std::string *error)
    {
        ++pos_;
        value->type = Value::Type::Object;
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
            Value field_value;
            if (!parse_value(&field_value, error)) {
                return false;
            }
            value->object_value.push_back({std::move(key), std::move(field_value)});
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

    bool parse_array(Value *value, std::string *error)
    {
        ++pos_;
        value->type = Value::Type::Array;
        value->array_value.clear();
        skip_whitespace();
        if (pos_ < input_.size() && input_[pos_] == ']') {
            ++pos_;
            return true;
        }

        while (pos_ < input_.size()) {
            Value item;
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

} // namespace

bool parse(std::string_view input, Value *value, std::string *error)
{
    if (value == nullptr) {
        set_error(error, "JSON output is null");
        return false;
    }

    Parser parser(input);
    return parser.parse_root(value, error);
}

const Value *field(const Value &value, std::string_view key)
{
    if (value.type != Value::Type::Object) {
        return nullptr;
    }

    for (const auto &item : value.object_value) {
        if (item.first == key) {
            return &item.second;
        }
    }
    return nullptr;
}

bool string_field(const Value &object, std::string_view key, std::string *out, bool *present)
{
    const Value *item = field(object, key);
    if (item == nullptr) {
        if (present != nullptr) {
            *present = false;
        }
        return true;
    }
    if (present != nullptr) {
        *present = true;
    }
    if (item->type != Value::Type::String) {
        return false;
    }
    if (out != nullptr) {
        *out = item->string_value;
    }
    return true;
}

bool number_field(const Value &object, std::string_view key, double *out, bool *present)
{
    const Value *item = field(object, key);
    if (item == nullptr) {
        if (present != nullptr) {
            *present = false;
        }
        return true;
    }
    if (present != nullptr) {
        *present = true;
    }
    if (item->type != Value::Type::Number) {
        return false;
    }
    if (out != nullptr) {
        *out = item->number_value;
    }
    return true;
}

} // namespace zigbee_mirror::json
