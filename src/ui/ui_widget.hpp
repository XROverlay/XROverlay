#pragma once

#include "core/core_overlay_math.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ui {

enum class WidgetKind {
    Row,
    Column,
    Stack,
    Panel,
    Text,
    Button,
    Slider,
    Toggle,
    Progress,
    Spacer,
    Tabs,
    Page,
};

enum class Align {
    Start,
    Center,
    End,
    Stretch,
};

enum class Justify {
    Start,
    Center,
    End,
    SpaceBetween,
};

enum class FontWeight {
    Normal,
    SemiBold,
    Bold,
};

struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

struct Length {
    enum class Mode {
        Auto,
        Px,
        Percent,
        Fill,
    };
    Mode mode = Mode::Auto;
    float value = 0.0f;
};

struct Edges {
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    float left = 0.0f;
};

struct NumberSource {
    double literal = 0.0;
    std::string binding;

    [[nodiscard]] bool IsBound() const noexcept { return !binding.empty(); }
};

struct Style {
    Length width;
    Length height;
    Edges padding;
    float gap = 0.0f;
    std::optional<Color> bg;
    std::optional<Color> hoverBg;
    Color color{0.91f, 0.925f, 0.95f, 1.0f};
    Color accent{0.31f, 0.55f, 1.0f, 1.0f};
    float borderWidth = 0.0f;
    Color borderColor{1.0f, 1.0f, 1.0f, 0.12f};
    float radius = 0.0f;
    float fontSize = 14.0f;
    FontWeight weight = FontWeight::Normal;
    Align align = Align::Stretch;
    Justify justify = Justify::Start;
    NumberSource opacity{1.0, {}};
    float grow = 0.0f;
};

struct Widget {
    WidgetKind kind = WidgetKind::Column;
    std::string id;
    Style style;
    std::string text;
    NumberSource value;
    NumberSource checked;
    double min = 0.0;
    double max = 1.0;
    double step = 0.0;
    std::string onClick;
    std::string onPress;
    std::string onChange;
    std::string onRightClick;
    std::string onMiddleClick;
    std::string onLongPress;
    std::vector<Widget> children;
    std::vector<xr::Rect> parts;
    xr::Rect rect{};
    double localValue = 0.0;
    int line = 0;
    int column = 0;
};

using VarValue = std::variant<double, std::string>;

struct StateInit {
    std::string name;
    VarValue value;
};

[[nodiscard]] constexpr bool IsContainer(WidgetKind eKind) noexcept
{
    return eKind == WidgetKind::Row || eKind == WidgetKind::Column || eKind == WidgetKind::Stack || eKind == WidgetKind::Panel ||
           eKind == WidgetKind::Tabs || eKind == WidgetKind::Page;
}

[[nodiscard]] constexpr bool IsInteractive(WidgetKind eKind) noexcept
{
    return eKind == WidgetKind::Button || eKind == WidgetKind::Slider || eKind == WidgetKind::Toggle || eKind == WidgetKind::Tabs;
}

[[nodiscard]] std::string_view ToString(WidgetKind eKind) noexcept;

[[nodiscard]] std::optional<WidgetKind> WidgetKindFromName(std::string_view svName) noexcept;

}
