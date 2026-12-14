#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lang {

enum class ValueKind {
    Number,
    Percent,
    String,
    Color,
    Identifier,
    Binding,
};

struct Value {
    ValueKind kind = ValueKind::Number;
    double number = 0.0;
    std::uint32_t color = 0;
    std::string text;
    int line = 0;
    int column = 0;
};

struct Property {
    std::string name;
    std::vector<Value> values;
    int line = 0;
    int column = 0;
};

struct Element {
    std::string type;
    std::vector<Property> properties;
    std::vector<Element> children;
    int line = 0;
    int column = 0;

    [[nodiscard]] const Property* Find(std::string_view svName) const noexcept
    {
        for (const Property& objProperty : properties) {
            if (objProperty.name == svName) {
                return &objProperty;
            }
        }
        return nullptr;
    }
};

struct StateDecl {
    std::string name;
    Value value;
    int line = 0;
    int column = 0;
};

struct Theme {
    std::string name;
    std::map<std::string, Value, std::less<>> tokens;
    std::vector<Element> defaults;

    [[nodiscard]] const Value* Token(std::string_view svKey) const noexcept
    {
        const auto itIt = tokens.find(svKey);
        return itIt == tokens.end() ? nullptr : &itIt->second;
    }
};

struct Document {
    Element root;
    std::vector<StateDecl> states;
    std::string themeName;
    std::optional<Theme> theme;
};

}
