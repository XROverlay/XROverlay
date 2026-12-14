#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace json {

struct Value;

using Object = std::map<std::string, Value, std::less<>>;
using Array = std::vector<Value>;

struct Value {
    std::variant<std::nullptr_t, bool, double, std::string, std::shared_ptr<Array>, std::shared_ptr<Object>> data;

    [[nodiscard]] const std::string* AsString() const noexcept { return std::get_if<std::string>(&data); }
    [[nodiscard]] const double* AsNumber() const noexcept { return std::get_if<double>(&data); }
    [[nodiscard]] const bool* AsBool() const noexcept { return std::get_if<bool>(&data); }
    [[nodiscard]] const Object* AsObject() const noexcept
    {
        const auto* pP = std::get_if<std::shared_ptr<Object>>(&data);
        return pP ? pP->get() : nullptr;
    }
    [[nodiscard]] const Array* AsArray() const noexcept
    {
        const auto* pP = std::get_if<std::shared_ptr<Array>>(&data);
        return pP ? pP->get() : nullptr;
    }
};

struct ParseResult {
    std::optional<Value> value;
    std::string error;
};

[[nodiscard]] ParseResult Parse(std::string_view svText);

[[nodiscard]] const Value* Find(const Object& objObject, std::string_view svKey);

[[nodiscard]] std::string Serialize(const Value& objValue, int iIndent = 2);

[[nodiscard]] Value MakeObject();
[[nodiscard]] Value MakeArray();
Object& ObjectOf(Value& objValue);
Array& ArrayOf(Value& objValue);

}
