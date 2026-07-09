#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace zigbee_mirror::json {

struct Value {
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
    std::vector<std::pair<std::string, Value>> object_value;
    std::vector<Value> array_value;
};

bool parse(std::string_view input, Value *value, std::string *error = nullptr);

const Value *field(const Value &value, std::string_view key);
bool string_field(const Value &object, std::string_view key, std::string *out, bool *present = nullptr);
bool number_field(const Value &object, std::string_view key, double *out, bool *present = nullptr);

} // namespace zigbee_mirror::json
