#include "ui/ui_layout.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ui {

namespace {

constexpr float kFSliderWidth = 120.0f;
constexpr float kFSliderHeight = 24.0f;
constexpr float kFToggleWidth = 40.0f;
constexpr float kFToggleHeight = 22.0f;
constexpr float kFProgressWidth = 80.0f;
constexpr float kFProgressHeight = 6.0f;

[[nodiscard]] float HorizontalPadding(const Style& objS) noexcept
{
    return objS.padding.left + objS.padding.right;
}

[[nodiscard]] float VerticalPadding(const Style& objS) noexcept
{
    return objS.padding.top + objS.padding.bottom;
}

[[nodiscard]] float ResolveCross(const Length& objLength, float fAvailable, float fIntrinsic, Align eAlign) noexcept
{
    switch (objLength.mode) {
    case Length::Mode::Px:
        return objLength.value;
    case Length::Mode::Percent:
        return fAvailable * objLength.value / 100.0f;
    case Length::Mode::Fill:
        return fAvailable;
    case Length::Mode::Auto:
        break;
    }
    return eAlign == Align::Stretch ? fAvailable : std::min(fIntrinsic, fAvailable);
}

[[nodiscard]] float AlignOffset(Align eAlign, float fFreeSpace) noexcept
{
    const float fSpace = std::max(0.0f, fFreeSpace);
    switch (eAlign) {
    case Align::Center:
        return fSpace * 0.5f;
    case Align::End:
        return fSpace;
    default:
        return 0.0f;
    }
}

void Collapse(Widget& objW)
{
    objW.rect = {0.0f, 0.0f, 0.0f, 0.0f};
    objW.parts.clear();
    for (Widget& objChild : objW.children) {
        Collapse(objChild);
    }
}

[[nodiscard]] int SelectedIndex(const Widget& objW, const LayoutContext& objCtx)
{
    const int iCount = static_cast<int>(objW.children.size());
    const int iRaw = objCtx.selected ? objCtx.selected(objW) : static_cast<int>(objW.localValue);
    return iRaw < 0 ? 0 : (iRaw >= iCount ? iCount - 1 : iRaw);
}

void Arrange(Widget& objW, const xr::Rect& rcRect, const LayoutContext& objCtx);

void ArrangeTabs(Widget& objW, const xr::Rect& rcContent, const LayoutContext& objCtx)
{
    const float fBar = TabBarHeight(objW);
    objW.parts.clear();
    float fX = rcContent.x;
    for (const Widget& objPage : objW.children) {
        const float fLabelWidth = objCtx.measure(objCtx.resolve(objPage), objW.style.fontSize, objW.style.weight).width + kTabPadding * 2.0f;
        objW.parts.push_back({fX, rcContent.y, fLabelWidth, fBar});
        fX += fLabelWidth + 4.0f;
    }
    const int iSelected = SelectedIndex(objW, objCtx);
    const float fTop = rcContent.y + fBar + objW.style.gap;
    const xr::Rect rcPageRect{rcContent.x, fTop, rcContent.width, std::max(0.0f, rcContent.y + rcContent.height - fTop)};
    for (int iIndex = 0; iIndex < static_cast<int>(objW.children.size()); ++iIndex) {
        if (iIndex == iSelected) {
            Arrange(objW.children[static_cast<std::size_t>(iIndex)], rcPageRect, objCtx);
        } else {
            Collapse(objW.children[static_cast<std::size_t>(iIndex)]);
        }
    }
}

void Arrange(Widget& objW, const xr::Rect& rcRect, const LayoutContext& objCtx)
{
    objW.rect = rcRect;
    if (!IsContainer(objW.kind) || objW.children.empty()) {
        return;
    }

    const Style& objS = objW.style;
    const xr::Rect rcContent{rcRect.x + objS.padding.left, rcRect.y + objS.padding.top, std::max(0.0f, rcRect.width - HorizontalPadding(objS)),
                           std::max(0.0f, rcRect.height - VerticalPadding(objS))};

    if (objW.kind == WidgetKind::Tabs) {
        ArrangeTabs(objW, rcContent, objCtx);
        return;
    }

    if (objW.kind == WidgetKind::Stack) {
        for (Widget& objChild : objW.children) {
            const Size objIntrinsic = MeasureIntrinsic(objChild, objCtx);
            const float fWidth = ResolveCross(objChild.style.width, rcContent.width, objIntrinsic.width, objS.align);
            const float fHeight = ResolveCross(objChild.style.height, rcContent.height, objIntrinsic.height, objS.align);
            Arrange(objChild,
                    {rcContent.x + AlignOffset(objS.align, rcContent.width - fWidth), rcContent.y + AlignOffset(objS.align, rcContent.height - fHeight),
                     fWidth, fHeight},
                    objCtx);
        }
        return;
    }

    const bool bHorizontal = objW.kind == WidgetKind::Row;
    const float fMainAvailable = bHorizontal ? rcContent.width : rcContent.height;
    const float fCrossAvailable = bHorizontal ? rcContent.height : rcContent.width;
    const std::size_t nCount = objW.children.size();

    std::vector<float> vecBase(nCount, 0.0f);
    std::vector<float> vecGrow(nCount, 0.0f);
    std::vector<bool> vecShrinkable(nCount, false);
    std::vector<Size> vecIntrinsic(nCount);
    float fUsed = objS.gap * static_cast<float>(nCount - 1);
    float fTotalGrow = 0.0f;

    for (std::size_t nIndex = 0; nIndex < nCount; ++nIndex) {
        const Widget& objChild = objW.children[nIndex];
        vecIntrinsic[nIndex] = MeasureIntrinsic(objChild, objCtx);
        const Length& objMainLength = bHorizontal ? objChild.style.width : objChild.style.height;
        const float fIntrinsicMain = bHorizontal ? vecIntrinsic[nIndex].width : vecIntrinsic[nIndex].height;
        switch (objMainLength.mode) {
        case Length::Mode::Px:
            vecBase[nIndex] = objMainLength.value;
            break;
        case Length::Mode::Percent:
            vecBase[nIndex] = fMainAvailable * objMainLength.value / 100.0f;
            break;
        case Length::Mode::Fill:
            vecGrow[nIndex] = std::max(objChild.style.grow, 1.0f);
            break;
        case Length::Mode::Auto:
            vecBase[nIndex] = fIntrinsicMain;
            vecGrow[nIndex] = objChild.style.grow;
            vecShrinkable[nIndex] = true;
            break;
        }
        fUsed += vecBase[nIndex];
        fTotalGrow += vecGrow[nIndex];
    }

    float fFreeSpace = fMainAvailable - fUsed;
    if (fFreeSpace > 0.0f && fTotalGrow > 0.0f) {
        for (std::size_t nIndex = 0; nIndex < nCount; ++nIndex) {
            vecBase[nIndex] += fFreeSpace * vecGrow[nIndex] / fTotalGrow;
        }
        fFreeSpace = 0.0f;
    } else if (fFreeSpace < 0.0f) {
        float fShrinkTotal = 0.0f;
        for (std::size_t nIndex = 0; nIndex < nCount; ++nIndex) {
            fShrinkTotal += vecShrinkable[nIndex] ? vecBase[nIndex] : 0.0f;
        }
        if (fShrinkTotal > 0.0f) {
            const float fFactor = std::max(0.0f, 1.0f + fFreeSpace / fShrinkTotal);
            for (std::size_t nIndex = 0; nIndex < nCount; ++nIndex) {
                if (vecShrinkable[nIndex]) {
                    vecBase[nIndex] *= fFactor;
                }
            }
        }
        fFreeSpace = 0.0f;
    }

    float fCursor = 0.0f;
    float fSpacing = objS.gap;
    if (fFreeSpace > 0.0f) {
        switch (objS.justify) {
        case Justify::Center:
            fCursor = fFreeSpace * 0.5f;
            break;
        case Justify::End:
            fCursor = fFreeSpace;
            break;
        case Justify::SpaceBetween:
            if (nCount > 1) {
                fSpacing += fFreeSpace / static_cast<float>(nCount - 1);
            }
            break;
        case Justify::Start:
            break;
        }
    }

    for (std::size_t nIndex = 0; nIndex < nCount; ++nIndex) {
        Widget& objChild = objW.children[nIndex];
        const Length& objCrossLength = bHorizontal ? objChild.style.height : objChild.style.width;
        const float fIntrinsicCross = bHorizontal ? vecIntrinsic[nIndex].height : vecIntrinsic[nIndex].width;
        const float fCrossSize = ResolveCross(objCrossLength, fCrossAvailable, fIntrinsicCross, objS.align);
        const float fCrossOffset = AlignOffset(objS.align, fCrossAvailable - fCrossSize);
        const xr::Rect rcChildRect = bHorizontal
                                       ? xr::Rect{rcContent.x + fCursor, rcContent.y + fCrossOffset, vecBase[nIndex], fCrossSize}
                                       : xr::Rect{rcContent.x + fCrossOffset, rcContent.y + fCursor, fCrossSize, vecBase[nIndex]};
        Arrange(objChild, rcChildRect, objCtx);
        fCursor += vecBase[nIndex] + fSpacing;
    }
}

}

float TabBarHeight(const Widget& objTabs) noexcept
{
    return std::ceil(objTabs.style.fontSize * 1.3f) + 12.0f;
}

TextMetrics EstimateText(std::string_view svText, float fFontSize, FontWeight eWeight) noexcept
{
    std::size_t nCodePoints = 0;
    for (const char chC : svText) {
        nCodePoints += (static_cast<unsigned char>(chC) & 0xC0) != 0x80 ? 1 : 0;
    }
    const float fFactor = eWeight == FontWeight::Normal ? 0.52f : 0.56f;
    return {static_cast<float>(nCodePoints) * fFontSize * fFactor, fFontSize * 1.3f};
}

Size MeasureIntrinsic(const Widget& objW, const LayoutContext& objCtx)
{
    const Style& objS = objW.style;
    Size objSize;
    switch (objW.kind) {
    case WidgetKind::Text:
    case WidgetKind::Button: {
        const TextMetrics objM = objCtx.measure(objCtx.resolve(objW), objS.fontSize, objS.weight);
        objSize = {objM.width + HorizontalPadding(objS), objM.height + VerticalPadding(objS)};
        break;
    }
    case WidgetKind::Slider:
        objSize = {kFSliderWidth, kFSliderHeight};
        break;
    case WidgetKind::Toggle:
        objSize = {kFToggleWidth, kFToggleHeight};
        break;
    case WidgetKind::Progress:
        objSize = {kFProgressWidth, kFProgressHeight};
        break;
    case WidgetKind::Spacer:
        break;
    case WidgetKind::Tabs: {
        float fTabsWidth = 0.0f;
        Size objPages;
        for (const Widget& objPage : objW.children) {
            fTabsWidth += objCtx.measure(objCtx.resolve(objPage), objS.fontSize, objS.weight).width + kTabPadding * 2.0f + 4.0f;
            const Size objC = MeasureIntrinsic(objPage, objCtx);
            objPages = {std::max(objPages.width, objC.width), std::max(objPages.height, objC.height)};
        }
        objSize = {std::max(fTabsWidth, objPages.width) + HorizontalPadding(objS), TabBarHeight(objW) + objS.gap + objPages.height + VerticalPadding(objS)};
        break;
    }
    case WidgetKind::Page:
    case WidgetKind::Row:
    case WidgetKind::Column:
    case WidgetKind::Panel:
    case WidgetKind::Stack: {
        const bool bHorizontal = objW.kind == WidgetKind::Row;
        const bool bStacked = objW.kind == WidgetKind::Stack;
        for (const Widget& objChild : objW.children) {
            const Size objC = MeasureIntrinsic(objChild, objCtx);
            if (bStacked) {
                objSize = {std::max(objSize.width, objC.width), std::max(objSize.height, objC.height)};
            } else if (bHorizontal) {
                objSize = {objSize.width + objC.width, std::max(objSize.height, objC.height)};
            } else {
                objSize = {std::max(objSize.width, objC.width), objSize.height + objC.height};
            }
        }
        if (!bStacked && objW.children.size() > 1) {
            const float fGaps = objS.gap * static_cast<float>(objW.children.size() - 1);
            (bHorizontal ? objSize.width : objSize.height) += fGaps;
        }
        objSize.width += HorizontalPadding(objS);
        objSize.height += VerticalPadding(objS);
        break;
    }
    }
    if (objS.width.mode == Length::Mode::Px) {
        objSize.width = objS.width.value;
    }
    if (objS.height.mode == Length::Mode::Px) {
        objSize.height = objS.height.value;
    }
    return objSize;
}

void ComputeLayout(Widget& objRoot, const xr::Rect& rcBounds, const LayoutContext& objContext)
{
    Arrange(objRoot, rcBounds, objContext);
}

SliderGeometry SliderGeometryFor(const Widget& objW) noexcept
{
    const xr::Rect& rcR = objW.rect;
    const float fThumb = std::min(9.0f, rcR.height * 0.5f);
    return {rcR.x + fThumb, rcR.x + rcR.width - fThumb, rcR.y + rcR.height * 0.5f, fThumb, std::min(6.0f, rcR.height)};
}

xr::Rect ToggleRectFor(const Widget& objW) noexcept
{
    const xr::Rect& rcR = objW.rect;
    const float fWidth = std::min(kFToggleWidth, rcR.width);
    const float fHeight = std::min(kFToggleHeight, rcR.height);
    return {rcR.x, rcR.y + (rcR.height - fHeight) * 0.5f, fWidth, fHeight};
}

}
