#pragma once

#include "core/core_overlay_math.hpp"
#include "ui/ui_widget.hpp"

#include <functional>
#include <string>
#include <string_view>

namespace ui {

struct TextMetrics {
    float width = 0.0f;
    float height = 0.0f;
};

struct Size {
    float width = 0.0f;
    float height = 0.0f;
};

using TextMeasurer = std::function<TextMetrics(std::string_view svText, float fFontSize, FontWeight eWeight)>;
using TextResolver = std::function<std::string(const Widget&)>;

struct LayoutContext {
    TextMeasurer measure;
    TextResolver resolve;
    std::function<int(const Widget&)> selected;
};

inline constexpr float kTabPadding = 14.0f;

[[nodiscard]] float TabBarHeight(const Widget& objTabs) noexcept;

struct SliderGeometry {
    float left = 0.0f;
    float right = 0.0f;
    float centerY = 0.0f;
    float thumbRadius = 0.0f;
    float trackHeight = 0.0f;
};

[[nodiscard]] TextMetrics EstimateText(std::string_view svText, float fFontSize, FontWeight eWeight) noexcept;

[[nodiscard]] Size MeasureIntrinsic(const Widget& objWidget, const LayoutContext& objContext);

void ComputeLayout(Widget& objRoot, const xr::Rect& rcBounds, const LayoutContext& objContext);

[[nodiscard]] SliderGeometry SliderGeometryFor(const Widget& objWidget) noexcept;

[[nodiscard]] xr::Rect ToggleRectFor(const Widget& objWidget) noexcept;

[[nodiscard]] constexpr bool Contains(const xr::Rect& rcRect, float fX, float fY) noexcept
{
    return fX >= rcRect.x && fY >= rcRect.y && fX < rcRect.x + rcRect.width && fY < rcRect.y + rcRect.height;
}

}
