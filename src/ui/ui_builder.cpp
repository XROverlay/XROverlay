#include "ui/ui_builder.hpp"

#include "ui/ui_format.hpp"

#include <array>
#include <format>
#include <initializer_list>
#include <utility>

namespace ui {

namespace {


struct BuildError {
    lang::Diagnostic m_errDiagnostic;
};

constexpr std::array<std::pair<std::string_view, WidgetKind>, 12> kRgKinds{{
    {"row", WidgetKind::Row},
    {"column", WidgetKind::Column},
    {"stack", WidgetKind::Stack},
    {"panel", WidgetKind::Panel},
    {"text", WidgetKind::Text},
    {"button", WidgetKind::Button},
    {"slider", WidgetKind::Slider},
    {"toggle", WidgetKind::Toggle},
    {"progress", WidgetKind::Progress},
    {"spacer", WidgetKind::Spacer},
    {"tabs", WidgetKind::Tabs},
    {"page", WidgetKind::Page},
}};

[[noreturn]] void Fail(int iLine, int iColumn, std::string strMessage)
{
    throw BuildError{lang::Diagnostic{iLine, iColumn, std::move(strMessage)}};
}

[[noreturn]] void Fail(const lang::Value& objAt, std::string strMessage)
{
    Fail(objAt.line, objAt.column, std::move(strMessage));
}

[[nodiscard]] Color ToColor(std::uint32_t uRgba) noexcept
{
    return {static_cast<float>((uRgba >> 24) & 0xFF) / 255.0f, static_cast<float>((uRgba >> 16) & 0xFF) / 255.0f,
            static_cast<float>((uRgba >> 8) & 0xFF) / 255.0f, static_cast<float>(uRgba & 0xFF) / 255.0f};
}

[[nodiscard]] constexpr Color Rgb(std::uint32_t uRgb, float fAlpha = 1.0f) noexcept
{
    return {static_cast<float>((uRgb >> 16) & 0xFF) / 255.0f, static_cast<float>((uRgb >> 8) & 0xFF) / 255.0f,
            static_cast<float>(uRgb & 0xFF) / 255.0f, fAlpha};
}

const lang::Value& Single(const lang::Property& objP)
{
    if (objP.values.size() != 1) {
        Fail(objP.values[1], std::format("property '{}' takes a single value", objP.name));
    }
    return objP.values[0];
}

double ExpectDouble(const lang::Property& objP)
{
    const lang::Value& objV = Single(objP);
    if (objV.kind != lang::ValueKind::Number) {
        Fail(objV, std::format("property '{}' expects a number, found '{}'", objP.name, objV.text));
    }
    return objV.number;
}

float ExpectNumber(const lang::Property& objP)
{
    return static_cast<float>(ExpectDouble(objP));
}

float ExpectNonNegative(const lang::Property& objP)
{
    const float fValue = ExpectNumber(objP);
    if (fValue < 0.0f) {
        Fail(objP.values[0], std::format("property '{}' must not be negative", objP.name));
    }
    return fValue;
}

Color ExpectColor(const lang::Property& objP, const lang::Value& objV)
{
    if (objV.kind != lang::ValueKind::Color) {
        Fail(objV, std::format("property '{}' expects a color like #RRGGBB or #RRGGBBAA, found '{}'", objP.name, objV.text));
    }
    return ToColor(objV.color);
}

Length ExpectLength(const lang::Property& objP)
{
    const lang::Value& objV = Single(objP);
    switch (objV.kind) {
    case lang::ValueKind::Number:
        if (objV.number < 0.0) {
            Fail(objV, std::format("property '{}' must not be negative", objP.name));
        }
        return {Length::Mode::Px, static_cast<float>(objV.number)};
    case lang::ValueKind::Percent:
        return {Length::Mode::Percent, static_cast<float>(objV.number)};
    case lang::ValueKind::Identifier:
        if (objV.text == "fill") {
            return {Length::Mode::Fill, 0.0f};
        }
        if (objV.text == "auto") {
            return {Length::Mode::Auto, 0.0f};
        }
        break;
    default:
        break;
    }
    Fail(objV, std::format("property '{}' expects a number, a percentage, 'fill' or 'auto', found '{}'", objP.name, objV.text));
}

Edges ExpectEdges(const lang::Property& objP)
{
    std::array<float, 4> rgN{};
    if (objP.values.size() != 1 && objP.values.size() != 2 && objP.values.size() != 4) {
        Fail(objP.line, objP.column, std::format("property '{}' takes 1, 2 or 4 numbers (top right bottom left)", objP.name));
    }
    for (std::size_t nIndex = 0; nIndex < objP.values.size(); ++nIndex) {
        const lang::Value& objV = objP.values[nIndex];
        if (objV.kind != lang::ValueKind::Number || objV.number < 0.0) {
            Fail(objV, std::format("property '{}' expects non-negative numbers, found '{}'", objP.name, objV.text));
        }
        rgN[nIndex] = static_cast<float>(objV.number);
    }
    switch (objP.values.size()) {
    case 1:
        return {rgN[0], rgN[0], rgN[0], rgN[0]};
    case 2:
        return {rgN[0], rgN[1], rgN[0], rgN[1]};
    default:
        return {rgN[0], rgN[1], rgN[2], rgN[3]};
    }
}

std::string_view ExpectIdentifier(const lang::Property& objP, std::initializer_list<std::string_view> objAllowed)
{
    const lang::Value& objV = Single(objP);
    if (objV.kind == lang::ValueKind::Identifier) {
        for (const std::string_view svOption : objAllowed) {
            if (objV.text == svOption) {
                return svOption;
            }
        }
    }
    std::string strList;
    for (const std::string_view svOption : objAllowed) {
        strList += strList.empty() ? "" : ", ";
        strList += svOption;
    }
    Fail(objV, std::format("property '{}' expects one of: {}; found '{}'", objP.name, strList, objV.text));
}

Align ExpectAlign(const lang::Property& objP)
{
    const std::string_view svV = ExpectIdentifier(objP, {"start", "left", "top", "center", "end", "right", "bottom", "stretch"});
    if (svV == "center") {
        return Align::Center;
    }
    if (svV == "end" || svV == "right" || svV == "bottom") {
        return Align::End;
    }
    if (svV == "stretch") {
        return Align::Stretch;
    }
    return Align::Start;
}

Justify ExpectJustify(const lang::Property& objP)
{
    const std::string_view svV = ExpectIdentifier(objP, {"start", "center", "end", "space_between"});
    if (svV == "center") {
        return Justify::Center;
    }
    if (svV == "end") {
        return Justify::End;
    }
    if (svV == "space_between") {
        return Justify::SpaceBetween;
    }
    return Justify::Start;
}

FontWeight ExpectWeight(const lang::Property& objP)
{
    const std::string_view svV = ExpectIdentifier(objP, {"normal", "semibold", "bold"});
    if (svV == "bold") {
        return FontWeight::Bold;
    }
    return svV == "semibold" ? FontWeight::SemiBold : FontWeight::Normal;
}

NumberSource ExpectNumberSource(const lang::Property& objP)
{
    const lang::Value& objV = Single(objP);
    switch (objV.kind) {
    case lang::ValueKind::Number:
        return {objV.number, {}};
    case lang::ValueKind::Binding:
        return {0.0, std::string{SplitBinding(objV.text).first}};
    case lang::ValueKind::Identifier:
        if (objV.text == "true") {
            return {1.0, {}};
        }
        if (objV.text == "false") {
            return {0.0, {}};
        }
        break;
    default:
        break;
    }
    Fail(objV, std::format("property '{}' expects a number, true/false or a binding like {{name}}, found '{}'", objP.name, objV.text));
}

std::string ExpectText(const lang::Property& objP)
{
    const lang::Value& objV = Single(objP);
    if (objV.kind == lang::ValueKind::String) {
        return objV.text;
    }
    if (objV.kind == lang::ValueKind::Binding) {
        return "{" + objV.text + "}";
    }
    Fail(objV, std::format("property '{}' expects a string like \"Hello {{name}}\", found '{}'", objP.name, objV.text));
}

std::string ExpectName(const lang::Property& objP)
{
    const lang::Value& objV = Single(objP);
    if (objV.kind != lang::ValueKind::Identifier && objV.kind != lang::ValueKind::String) {
        Fail(objV, std::format("property '{}' expects a name, found '{}'", objP.name, objV.text));
    }
    if (objV.text.empty()) {
        Fail(objV, std::format("property '{}' must not be empty", objP.name));
    }
    return objV.text;
}

void RequireKind(const lang::Property& objP, const Widget& objW, std::initializer_list<WidgetKind> objKinds)
{
    for (const WidgetKind eKind : objKinds) {
        if (objW.kind == eKind) {
            return;
        }
    }
    Fail(objP.line, objP.column, std::format("property '{}' is not supported on '{}'", objP.name, ToString(objW.kind)));
}

void ApplyDefaults(Widget& objW)
{
    switch (objW.kind) {
    case WidgetKind::Button:
        objW.style.bg = Rgb(0x2A3342);
        objW.style.radius = 10.0f;
        objW.style.padding = {6.0f, 14.0f, 6.0f, 14.0f};
        objW.style.align = Align::Center;
        objW.style.weight = FontWeight::SemiBold;
        break;
    case WidgetKind::Slider:
        objW.style.bg = Rgb(0x2A3342);
        objW.style.color = Rgb(0xFFFFFF);
        break;
    case WidgetKind::Toggle:
        objW.style.bg = Rgb(0x3A4352);
        objW.style.color = Rgb(0xFFFFFF);
        break;
    case WidgetKind::Progress:
        objW.style.bg = Rgb(0x2A3342);
        break;
    case WidgetKind::Spacer:
        objW.style.grow = 1.0f;
        break;
    case WidgetKind::Text:
        objW.style.align = Align::Start;
        break;
    case WidgetKind::Tabs:
        objW.style.gap = 8.0f;
        objW.style.fontSize = 13.0f;
        objW.style.weight = FontWeight::SemiBold;
        objW.style.bg = Rgb(0x222936);
        objW.style.radius = 999.0f;
        break;
    default:
        break;
    }
}

void ApplyProperty(Widget& objW, const lang::Property& objP)
{
    using enum WidgetKind;
    const std::string_view svN = objP.name;
    Style& objS = objW.style;
    if (svN == "id") {
        objW.id = ExpectName(objP);
    } else if (svN == "width") {
        objS.width = ExpectLength(objP);
    } else if (svN == "height") {
        objS.height = ExpectLength(objP);
    } else if (svN == "padding") {
        objS.padding = ExpectEdges(objP);
    } else if (svN == "gap") {
        RequireKind(objP, objW, {Row, Column, Stack, Panel, Tabs, Page});
        objS.gap = ExpectNonNegative(objP);
    } else if (svN == "bg") {
        objS.bg = ExpectColor(objP, Single(objP));
    } else if (svN == "hover_bg") {
        RequireKind(objP, objW, {Button});
        objS.hoverBg = ExpectColor(objP, Single(objP));
    } else if (svN == "color") {
        objS.color = ExpectColor(objP, Single(objP));
    } else if (svN == "accent") {
        RequireKind(objP, objW, {Slider, Toggle, Progress, Tabs});
        objS.accent = ExpectColor(objP, Single(objP));
    } else if (svN == "radius") {
        objS.radius = ExpectNonNegative(objP);
    } else if (svN == "border") {
        const lang::Value& objFirst = objP.values[0];
        if (objFirst.kind == lang::ValueKind::Identifier && objFirst.text == "none" && objP.values.size() == 1) {
            objS.borderWidth = 0.0f;
        } else {
            if (objFirst.kind != lang::ValueKind::Number || objFirst.number < 0.0 || objP.values.size() > 2) {
                Fail(objFirst, "property 'border' expects a width and optional color, like 'border: 1 #FFFFFF33', or 'none'");
            }
            objS.borderWidth = static_cast<float>(objFirst.number);
            if (objP.values.size() == 2) {
                objS.borderColor = ExpectColor(objP, objP.values[1]);
            }
        }
    } else if (svN == "font_size") {
        objS.fontSize = ExpectNumber(objP);
        if (objS.fontSize < 4.0f || objS.fontSize > 200.0f) {
            Fail(objP.values[0], "property 'font_size' must be between 4 and 200");
        }
    } else if (svN == "weight") {
        objS.weight = ExpectWeight(objP);
    } else if (svN == "align") {
        objS.align = ExpectAlign(objP);
    } else if (svN == "justify") {
        RequireKind(objP, objW, {Row, Column, Panel, Page});
        objS.justify = ExpectJustify(objP);
    } else if (svN == "opacity") {
        objS.opacity = ExpectNumberSource(objP);
    } else if (svN == "grow") {
        objS.grow = ExpectNonNegative(objP);
    } else if (svN == "text") {
        RequireKind(objP, objW, {Text, Button});
        objW.text = ExpectText(objP);
    } else if (svN == "title") {
        RequireKind(objP, objW, {Page});
        objW.text = ExpectText(objP);
    } else if (svN == "value") {
        RequireKind(objP, objW, {Slider, Progress, Tabs});
        objW.value = ExpectNumberSource(objP);
    } else if (svN == "min") {
        RequireKind(objP, objW, {Slider, Progress});
        objW.min = ExpectDouble(objP);
    } else if (svN == "max") {
        RequireKind(objP, objW, {Slider, Progress});
        objW.max = ExpectDouble(objP);
    } else if (svN == "step") {
        RequireKind(objP, objW, {Slider});
        objW.step = ExpectDouble(objP);
        if (objW.step < 0.0) {
            Fail(objP.values[0], "property 'step' must not be negative");
        }
    } else if (svN == "checked") {
        RequireKind(objP, objW, {Toggle});
        objW.checked = ExpectNumberSource(objP);
    } else if (svN == "on_click") {
        RequireKind(objP, objW, {Button});
        objW.onClick = ExpectName(objP);
    } else if (svN == "on_press") {
        RequireKind(objP, objW, {Button});
        objW.onPress = ExpectName(objP);
    } else if (svN == "on_change") {
        RequireKind(objP, objW, {Slider, Toggle, Tabs});
        objW.onChange = ExpectName(objP);
    } else if (svN == "on_right_click") {
        RequireKind(objP, objW, {Button});
        objW.onRightClick = ExpectName(objP);
    } else if (svN == "on_middle_click") {
        RequireKind(objP, objW, {Button});
        objW.onMiddleClick = ExpectName(objP);
    } else if (svN == "on_long_press") {
        RequireKind(objP, objW, {Button});
        objW.onLongPress = ExpectName(objP);
    } else {
        Fail(objP.line, objP.column, std::format("unknown property '{}' on '{}'", objP.name, ToString(objW.kind)));
    }
}

Widget BuildWidget(const lang::Element& objElement, const lang::Element* pParent, const lang::Theme* pTheme)
{
    const std::optional<WidgetKind> optKind = WidgetKindFromName(objElement.type);
    if (!optKind) {
        Fail(objElement.line, objElement.column,
             std::format("unknown element '{}' (expected row, column, stack, panel, tabs, page, text, button, slider, toggle, progress or spacer)",
                         objElement.type));
    }

    Widget objW;
    objW.kind = *optKind;
    objW.line = objElement.line;
    objW.column = objElement.column;
    ApplyDefaults(objW);
    if (pTheme) {
        for (const lang::Element& objDefaults : pTheme->defaults) {
            if (objDefaults.type != objElement.type) {
                continue;
            }
            for (const lang::Property& objProperty : objDefaults.properties) {
                if (!objElement.Find(objProperty.name)) {
                    ApplyProperty(objW, objProperty);
                }
            }
        }
    }
    for (const lang::Property& objProperty : objElement.properties) {
        ApplyProperty(objW, objProperty);
    }

    if (!objElement.children.empty() && !IsContainer(objW.kind)) {
        const lang::Element& objChild = objElement.children.front();
        Fail(objChild.line, objChild.column, std::format("'{}' cannot contain child elements", objElement.type));
    }
    if ((objW.kind == WidgetKind::Slider || objW.kind == WidgetKind::Progress) && !(objW.min < objW.max)) {
        Fail(objElement.line, objElement.column, std::format("'{}' needs min < max (got min {} max {})", objElement.type, objW.min, objW.max));
    }
    if (objW.kind == WidgetKind::Slider || objW.kind == WidgetKind::Progress) {
        objW.localValue = objW.value.IsBound() ? objW.min : objW.value.literal;
    } else if (objW.kind == WidgetKind::Toggle) {
        objW.localValue = objW.checked.literal;
    }

    if (objW.kind == WidgetKind::Page && (!pParent || pParent->type != "tabs")) {
        Fail(objElement.line, objElement.column, "'page' must be placed directly inside 'tabs'");
    }
    if (objW.kind == WidgetKind::Tabs) {
        if (objElement.children.empty()) {
            Fail(objElement.line, objElement.column, "'tabs' needs at least one 'page'");
        }
        for (const lang::Element& objChild : objElement.children) {
            if (objChild.type != "page") {
                Fail(objChild.line, objChild.column, std::format("'tabs' can only contain 'page' elements, found '{}'", objChild.type));
            }
        }
        objW.min = 0.0;
        objW.max = static_cast<double>(objElement.children.size() - 1);
        objW.localValue = objW.value.IsBound() ? 0.0 : objW.value.literal;
    }

    objW.children.reserve(objElement.children.size());
    for (const lang::Element& objChild : objElement.children) {
        objW.children.push_back(BuildWidget(objChild, &objElement, pTheme));
    }
    return objW;
}

StateInit BuildState(const lang::StateDecl& objDecl)
{
    const lang::Value& objV = objDecl.value;
    switch (objV.kind) {
    case lang::ValueKind::Number:
        return {objDecl.name, objV.number};
    case lang::ValueKind::String:
        return {objDecl.name, objV.text};
    case lang::ValueKind::Identifier:
        if (objV.text == "true" || objV.text == "false") {
            return {objDecl.name, objV.text == "true" ? 1.0 : 0.0};
        }
        break;
    default:
        break;
    }
    Fail(objV, std::format("state '{}' must start as a number, string, true or false", objDecl.name));
}

}

std::string_view ToString(WidgetKind eKind) noexcept
{
    for (const auto& [objName, eValue] : kRgKinds) {
        if (eValue == eKind) {
            return objName;
        }
    }
    return "widget";
}

std::optional<WidgetKind> WidgetKindFromName(std::string_view svName) noexcept
{
    for (const auto& [objCandidate, eValue] : kRgKinds) {
        if (objCandidate == svName) {
            return eValue;
        }
    }
    return std::nullopt;
}

BuildResult Build(const lang::Document& objDocument)
{
    BuildResult objResult;
    try {
        for (const lang::StateDecl& objDecl : objDocument.states) {
            objResult.states.push_back(BuildState(objDecl));
        }
        objResult.root = BuildWidget(objDocument.root, nullptr, objDocument.theme ? &*objDocument.theme : nullptr);
    } catch (const BuildError& errE) {
        objResult.root.reset();
        objResult.states.clear();
        objResult.error = errE.m_errDiagnostic;
    }
    return objResult;
}

}
