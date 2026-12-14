#include "core/core_assets.hpp"
#include "ui/ui_document.hpp"

#include "lang/lang_parser.hpp"
#include "ui/ui_builder.hpp"
#include "ui/ui_format.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>
#include <vector>

namespace ui {

namespace {

void CollectLocals(const Widget& objW, std::map<std::string, double, std::less<>>& mapOut)
{
    if (!objW.id.empty()) {
        mapOut[objW.id] = objW.localValue;
    }
    for (const Widget& objChild : objW.children) {
        CollectLocals(objChild, mapOut);
    }
}

void RestoreLocals(Widget& objW, const std::map<std::string, double, std::less<>>& mapSaved)
{
    if (!objW.id.empty()) {
        if (const auto itIt = mapSaved.find(objW.id); itIt != mapSaved.end()) {
            objW.localValue = (objW.kind == WidgetKind::Slider || objW.kind == WidgetKind::Progress || objW.kind == WidgetKind::Tabs) ? std::clamp(itIt->second, objW.min, objW.max) : itIt->second;
        }
    }
    for (Widget& objChild : objW.children) {
        RestoreLocals(objChild, mapSaved);
    }
}

const Widget* Find(const Widget& objW, std::string_view svId) noexcept
{
    if (objW.id == svId) {
        return &objW;
    }
    for (const Widget& objChild : objW.children) {
        if (const Widget* pFound = Find(objChild, svId)) {
            return pFound;
        }
    }
    return nullptr;
}

}

UiDocument::UiDocument(float fWidth, float fHeight) : m_fWidth(fWidth), m_fHeight(fHeight) {}

bool UiDocument::Load(std::string_view svSource)
{
    lang::ParseOptions objOptions;
    objOptions.resolveTheme = m_fnThemeResolver;
    objOptions.forcedTheme = m_strForcedTheme;
    lang::ParseResult objParsed = lang::Parse(svSource, objOptions);
    if (objParsed.error) {
        m_optLastError = objParsed.error;
        return false;
    }
    BuildResult objBuilt = Build(*objParsed.document);
    if (objBuilt.error) {
        m_optLastError = objBuilt.error;
        return false;
    }

    std::map<std::string, double, std::less<>> mapLocals;
    if (m_optRoot) {
        CollectLocals(*m_optRoot, mapLocals);
    }
    m_optRoot = std::move(objBuilt.root);
    RestoreLocals(*m_optRoot, mapLocals);
    m_strSource = std::string{svSource};
    m_strThemeName = objParsed.document->themeName;
    m_strFontFamily.clear();
    if (objParsed.document->theme) {
        if (const lang::Value* pFamily = objParsed.document->theme->Token("font_family"); pFamily && pFamily->kind == lang::ValueKind::String) {
            m_strFontFamily = pFamily->text;
        }
    }

    for (StateInit& objState : objBuilt.states) {
        if (!m_mapVariables.contains(objState.name)) {
            m_mapVariables.emplace(std::move(objState.name), std::move(objState.value));
        }
    }

    m_mapReferences.clear();
    CollectReferences(*m_optRoot);
    m_pHovered = nullptr;
    m_pPressed = nullptr;
    m_bDragging = false;
    m_optLastError.reset();
    m_bLayoutDirty = true;
    m_bRenderDirty = true;
    return true;
}

bool UiDocument::SetTheme(std::string strName)
{
    std::string strPrevious = std::exchange(m_strForcedTheme, std::move(strName));
    if (m_strSource.empty()) {
        return true;
    }
    const std::string strSource = m_strSource;
    if (!Load(strSource)) {
        m_strForcedTheme = std::move(strPrevious);
        return false;
    }
    return true;
}

bool UiDocument::LoadFile(const std::filesystem::path& objPath)
{
    if (!m_fnThemeResolver) {
        m_pFallbackThemes = std::make_shared<ThemeLibrary>(DefaultThemeDirectory(std::filesystem::absolute(objPath)));
        m_fnThemeResolver = [library = m_pFallbackThemes](std::string_view svName, std::string& strError) { return library->Get(svName, strError); };
    }
    std::optional<std::string> optSource = assets::Read(objPath);
    if (!optSource) {
        m_optLastError = lang::Diagnostic{0, 0, "cannot open '" + objPath.string() + "'"};
        return false;
    }
    return Load(*optSource);
}

const Widget* UiDocument::FindById(std::string_view svId) const noexcept
{
    return m_optRoot ? Find(*m_optRoot, svId) : nullptr;
}

void UiDocument::CollectReferences(const Widget& objW)
{
    std::vector<std::string> vecNames;
    CollectBindings(Translate(objW.text), vecNames);
    for (std::string& strName : vecNames) {
        m_mapReferences.insert_or_assign(std::move(strName), true);
    }
    if (objW.value.IsBound()) {
        if (objW.kind == WidgetKind::Tabs) {
            m_mapReferences.insert_or_assign(objW.value.binding, true);
        } else {
            m_mapReferences.try_emplace(objW.value.binding, false);
        }
    }
    for (const NumberSource* pSource : {&objW.checked, &objW.style.opacity}) {
        if (pSource->IsBound()) {
            m_mapReferences.try_emplace(pSource->binding, false);
        }
    }
    for (const Widget& objChild : objW.children) {
        CollectReferences(objChild);
    }
}

void UiDocument::SetVariable(std::string_view svName, VarValue objValue)
{
    const auto itIt = m_mapVariables.find(svName);
    if (itIt != m_mapVariables.end()) {
        if (itIt->second == objValue) {
            return;
        }
        itIt->second = std::move(objValue);
    } else {
        m_mapVariables.emplace(std::string{svName}, std::move(objValue));
    }
    if (const auto itRef = m_mapReferences.find(svName); itRef != m_mapReferences.end()) {
        m_bLayoutDirty = m_bLayoutDirty || itRef->second;
        m_bRenderDirty = true;
    }
}

const VarValue* UiDocument::Variable(std::string_view svName) const noexcept
{
    const auto itIt = m_mapVariables.find(svName);
    return itIt == m_mapVariables.end() ? nullptr : &itIt->second;
}

double UiDocument::Number(std::string_view svName, double dFallback) const noexcept
{
    const VarValue* pValue = Variable(svName);
    if (!pValue) {
        return dFallback;
    }
    if (const double* pNumber = std::get_if<double>(pValue)) {
        return std::isfinite(*pNumber) ? *pNumber : dFallback;
    }
    const std::string& strText = std::get<std::string>(*pValue);
    double dParsed = 0.0;
    const auto [pchPtr, errEc] = std::from_chars(strText.data(), strText.data() + strText.size(), dParsed);
    return (errEc == std::errc{} && pchPtr == strText.data() + strText.size()) ? dParsed : dFallback;
}

bool UiDocument::IsReferenced(std::string_view svName) const noexcept
{
    return m_mapReferences.contains(svName);
}

void UiDocument::SetTranslations(std::map<std::string, std::string, std::less<>> mapTable)
{
    m_mapTranslations = std::move(mapTable);
    if (m_optRoot) {
        m_mapReferences.clear();
        CollectReferences(*m_optRoot);
    }
    m_bLayoutDirty = true;
    m_bRenderDirty = true;
}

std::string UiDocument::Translate(std::string_view svText) const
{
    if (svText.size() < 2 || svText[0] != '@') {
        return std::string{svText};
    }
    if (svText[1] == '@') {
        return std::string{svText.substr(1)};
    }
    const std::string_view svKey = svText.substr(1);
    const auto itIt = m_mapTranslations.find(svKey);
    return itIt == m_mapTranslations.end() ? std::string{svKey} : itIt->second;
}

std::string UiDocument::ResolveText(const Widget& objWidget) const
{
    return Interpolate(Translate(objWidget.text), [this](std::string_view svName) { return Variable(svName); });
}

int UiDocument::SelectedTab(const Widget& objTabs) const noexcept
{
    return static_cast<int>(std::lround(WidgetValue(objTabs)));
}

double UiDocument::WidgetValue(const Widget& objW) const noexcept
{
    const double dRaw = objW.value.IsBound() ? Number(objW.value.binding, objW.min) : objW.localValue;
    return std::clamp(dRaw, objW.min, objW.max);
}

double UiDocument::WidgetFraction(const Widget& objW) const noexcept
{
    return objW.max > objW.min ? (WidgetValue(objW) - objW.min) / (objW.max - objW.min) : 0.0;
}

bool UiDocument::WidgetChecked(const Widget& objW) const noexcept
{
    return (objW.checked.IsBound() ? Number(objW.checked.binding, 0.0) : objW.localValue) != 0.0;
}

float UiDocument::WidgetOpacity(const Widget& objW) const noexcept
{
    const double dRaw = objW.style.opacity.IsBound() ? Number(objW.style.opacity.binding, 1.0) : objW.style.opacity.literal;
    return static_cast<float>(std::clamp(dRaw, 0.0, 1.0));
}

void UiDocument::SetActionHandler(std::function<void(const ActionEvent&)> fnHandler)
{
    m_fnHandler = std::move(fnHandler);
}

void UiDocument::UpdateLayout(const TextMeasurer& fnMeasurer)
{
    if (!m_optRoot || !m_bLayoutDirty) {
        return;
    }
    const LayoutContext objContext{fnMeasurer, [this](const Widget& objW) { return ResolveText(objW); },
                                [this](const Widget& objW) { return SelectedTab(objW); }};
    ComputeLayout(*m_optRoot, {0.0f, 0.0f, m_fWidth, m_fHeight}, objContext);
    m_bLayoutDirty = false;
}

Widget* UiDocument::HitTest(Widget& objW, float fX, float fY) noexcept
{
    if (!Contains(objW.rect, fX, fY) || WidgetOpacity(objW) <= 0.0f) {
        return nullptr;
    }
    if (objW.kind == WidgetKind::Tabs) {
        for (std::size_t nIndex = 0; nIndex < objW.parts.size(); ++nIndex) {
            if (Contains(objW.parts[nIndex], fX, fY)) {
                m_iHitTab = static_cast<int>(nIndex);
                return &objW;
            }
        }
    }
    for (auto itIt = objW.children.rbegin(); itIt != objW.children.rend(); ++itIt) {
        if (Widget* pHit = HitTest(*itIt, fX, fY)) {
            return pHit;
        }
    }
    return IsInteractive(objW.kind) ? &objW : nullptr;
}

void UiDocument::SetHovered(Widget* pWidget) noexcept
{
    const int iTab = pWidget && pWidget->kind == WidgetKind::Tabs ? m_iHitTab : -1;
    if (m_pHovered != pWidget || m_iHoveredTab != iTab) {
        m_pHovered = pWidget;
        m_iHoveredTab = iTab;
        m_bRenderDirty = true;
    }
}

void UiDocument::SetWidgetValue(Widget& objW, double dValue)
{
    NumberSource& objSource = objW.kind == WidgetKind::Toggle ? objW.checked : objW.value;
    if (objSource.IsBound()) {
        SetVariable(objSource.binding, dValue);
    } else if (objW.localValue != dValue) {
        objW.localValue = dValue;
    }
    m_bRenderDirty = true;
}

void UiDocument::Fire(const std::string& strAction, const Widget& objWidget, double dValue)
{
    if (!strAction.empty() && m_fnHandler) {
        m_fnHandler(ActionEvent{strAction, objWidget.id, dValue});
    }
}

void UiDocument::DragSlider(Widget& objSlider, float fX)
{
    const SliderGeometry objG = SliderGeometryFor(objSlider);
    const double dSpan = static_cast<double>(objG.right - objG.left);
    const double dT = dSpan > 0.0 ? std::clamp(static_cast<double>(fX - objG.left) / dSpan, 0.0, 1.0) : 0.0;
    double dValue = objSlider.min + dT * (objSlider.max - objSlider.min);
    if (objSlider.step > 0.0) {
        dValue = objSlider.min + std::round((dValue - objSlider.min) / objSlider.step) * objSlider.step;
        dValue = std::clamp(dValue, objSlider.min, objSlider.max);
    }
    if (std::abs(dValue - WidgetValue(objSlider)) < 1e-9) {
        return;
    }
    SetWidgetValue(objSlider, dValue);
    Fire(objSlider.onChange, objSlider, dValue);
}

void UiDocument::PointerMove(xr::Uv uvUv)
{
    if (!m_optRoot) {
        return;
    }
    const float fX = uvUv.u * m_fWidth;
    const float fY = uvUv.v * m_fHeight;
    if (m_pPressed && m_bDragging) {
        DragSlider(*m_pPressed, fX);
    }
    m_iHitTab = -1;
    SetHovered(HitTest(*m_optRoot, fX, fY));
}

void UiDocument::PointerDown(xr::Uv uvUv)
{
    PointerMove(uvUv);
    if (!m_pHovered || m_pPressed) {
        return;
    }
    m_pPressed = m_pHovered;
    m_iPressedTab = m_iHoveredTab;
    m_bRenderDirty = true;
    if (!m_pPressed->onPress.empty()) {
        Fire(m_pPressed->onPress, *m_pPressed, 1.0);
    }
    if (m_pPressed->kind == WidgetKind::Slider) {
        m_bDragging = true;
        DragSlider(*m_pPressed, uvUv.u * m_fWidth);
    }
}

void UiDocument::PointerUp(xr::Uv uvUv)
{
    PointerMove(uvUv);
    if (!m_pPressed) {
        return;
    }
    Widget& objWidget = *m_pPressed;
    const bool bWasDragging = m_bDragging;
    m_pPressed = nullptr;
    m_bDragging = false;
    m_bRenderDirty = true;
    if (bWasDragging || m_pHovered != &objWidget) {
        return;
    }
    if (objWidget.kind == WidgetKind::Tabs) {
        if (m_iPressedTab >= 0 && m_iPressedTab == m_iHoveredTab && m_iPressedTab != SelectedTab(objWidget)) {
            SetWidgetValue(objWidget, m_iPressedTab);
            m_bLayoutDirty = true;
            Fire(objWidget.onChange, objWidget, m_iPressedTab);
        }
    } else if (objWidget.kind == WidgetKind::Button) {
        Fire(objWidget.onClick, objWidget, 1.0);
    } else if (objWidget.kind == WidgetKind::Toggle) {
        const double dNext = WidgetChecked(objWidget) ? 0.0 : 1.0;
        SetWidgetValue(objWidget, dNext);
        Fire(objWidget.onChange, objWidget, dNext);
    }
}

void UiDocument::PointerLeave()
{
    if (m_pHovered || m_pPressed) {
        m_bRenderDirty = true;
    }
    m_pHovered = nullptr;
    m_iHoveredTab = -1;
    m_pPressed = nullptr;
    m_iPressedTab = -1;
    m_bDragging = false;
}

void UiDocument::PointerAltClick(xr::Uv uvUv, xr::AltButton eButton)
{
    PointerMove(uvUv);
    if (!m_pHovered || m_pPressed || m_pHovered->kind != WidgetKind::Button) {
        return;
    }
    Fire(eButton == xr::AltButton::Right ? m_pHovered->onRightClick : m_pHovered->onMiddleClick, *m_pHovered, 1.0);
}

void UiDocument::PointerLongPress(xr::Uv uvUv)
{
    PointerMove(uvUv);
    if (!m_pPressed || m_bDragging || m_pPressed != m_pHovered || m_pPressed->kind != WidgetKind::Button) {
        return;
    }
    Widget& objWidget = *m_pPressed;
    const std::string& strAction = objWidget.onLongPress.empty() ? objWidget.onRightClick : objWidget.onLongPress;
    if (strAction.empty()) {
        return;
    }
    m_pPressed = nullptr;
    m_bRenderDirty = true;
    Fire(strAction, objWidget, 1.0);
}

}
