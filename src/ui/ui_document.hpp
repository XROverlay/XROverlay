#pragma once

#include "core/core_interaction.hpp"
#include "lang/lang_diagnostic.hpp"
#include "lang/lang_parser.hpp"
#include "ui/ui_layout.hpp"
#include "ui/ui_theme_library.hpp"
#include "ui/ui_widget.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ui {

struct ActionEvent {
    std::string action;
    std::string widgetId;
    double value = 0.0;
};

class UiDocument final : public xr::PointerSink {
public:
    UiDocument(float fWidth, float fHeight);

    UiDocument(const UiDocument&) = delete;
    UiDocument& operator=(const UiDocument&) = delete;
    UiDocument(UiDocument&&) = delete;
    UiDocument& operator=(UiDocument&&) = delete;
    ~UiDocument() override = default;

    bool Load(std::string_view svSource);
    bool LoadFile(const std::filesystem::path& objPath);
    void SetThemeResolver(lang::ThemeResolver fnResolver) { m_fnThemeResolver = std::move(fnResolver); }
    void SetForcedTheme(std::string strName) { m_strForcedTheme = std::move(strName); }
    bool SetTheme(std::string strName);
    [[nodiscard]] const std::string& ActiveTheme() const noexcept { return m_strThemeName; }
    [[nodiscard]] bool IsDragging() const noexcept { return m_bDragging; }
    [[nodiscard]] const std::string& FontFamily() const noexcept { return m_strFontFamily; }

    [[nodiscard]] const std::optional<lang::Diagnostic>& LastError() const noexcept { return m_optLastError; }
    [[nodiscard]] bool HasContent() const noexcept { return m_optRoot.has_value(); }
    [[nodiscard]] const Widget* Root() const noexcept { return m_optRoot ? &*m_optRoot : nullptr; }
    [[nodiscard]] const Widget* FindById(std::string_view svId) const noexcept;
    [[nodiscard]] float Width() const noexcept { return m_fWidth; }
    [[nodiscard]] float Height() const noexcept { return m_fHeight; }

    void SetVariable(std::string_view svName, VarValue objValue);
    [[nodiscard]] const VarValue* Variable(std::string_view svName) const noexcept;
    [[nodiscard]] double Number(std::string_view svName, double dFallback) const noexcept;
    [[nodiscard]] bool IsReferenced(std::string_view svName) const noexcept;

    [[nodiscard]] std::string ResolveText(const Widget& objWidget) const;
    [[nodiscard]] double WidgetValue(const Widget& objWidget) const noexcept;
    [[nodiscard]] double WidgetFraction(const Widget& objWidget) const noexcept;
    [[nodiscard]] bool WidgetChecked(const Widget& objWidget) const noexcept;
    [[nodiscard]] float WidgetOpacity(const Widget& objWidget) const noexcept;
    [[nodiscard]] bool IsHovered(const Widget& objWidget) const noexcept { return m_pHovered == &objWidget; }
    [[nodiscard]] bool IsPressed(const Widget& objWidget) const noexcept { return m_pPressed == &objWidget; }
    [[nodiscard]] int SelectedTab(const Widget& objTabs) const noexcept;
    [[nodiscard]] int HoveredTab(const Widget& objTabs) const noexcept { return m_pHovered == &objTabs ? m_iHoveredTab : -1; }

    void SetTranslations(std::map<std::string, std::string, std::less<>> mapTable);
    [[nodiscard]] std::string Translate(std::string_view svText) const;

    void SetActionHandler(std::function<void(const ActionEvent&)> fnHandler);

    void UpdateLayout(const TextMeasurer& fnMeasurer);
    [[nodiscard]] bool NeedsLayout() const noexcept { return m_bLayoutDirty; }
    [[nodiscard]] bool NeedsRender() const noexcept { return m_bRenderDirty; }
    void MarkRendered() noexcept { m_bRenderDirty = false; }

    void PointerMove(xr::Uv uvUv) override;
    void PointerDown(xr::Uv uvUv) override;
    void PointerUp(xr::Uv uvUv) override;
    void PointerLeave() override;
    void PointerAltClick(xr::Uv uvUv, xr::AltButton eButton) override;
    void PointerLongPress(xr::Uv uvUv) override;

private:
    std::string m_strSource;
    std::string m_strForcedTheme;
    std::string m_strThemeName;
    std::string m_strFontFamily;
    lang::ThemeResolver m_fnThemeResolver;
    std::shared_ptr<ThemeLibrary> m_pFallbackThemes;
    [[nodiscard]] Widget* HitTest(Widget& objWidget, float fX, float fY) noexcept;
    void SetHovered(Widget* pWidget) noexcept;
    void DragSlider(Widget& objSlider, float fX);
    void SetWidgetValue(Widget& objWidget, double dValue);
    void Fire(const std::string& strAction, const Widget& objWidget, double dValue);
    void CollectReferences(const Widget& objWidget);

    float m_fWidth;
    float m_fHeight;
    std::optional<Widget> m_optRoot;
    std::map<std::string, VarValue, std::less<>> m_mapVariables;
    std::map<std::string, bool, std::less<>> m_mapReferences; // True when the binding can change layout.
    std::optional<lang::Diagnostic> m_optLastError;
    std::function<void(const ActionEvent&)> m_fnHandler;
    std::map<std::string, std::string, std::less<>> m_mapTranslations;
    Widget* m_pHovered = nullptr;
    int m_iHoveredTab = -1;
    int m_iHitTab = -1;
    int m_iPressedTab = -1;
    Widget* m_pPressed = nullptr;
    bool m_bDragging = false;
    bool m_bLayoutDirty = false;
    bool m_bRenderDirty = false;
};

}
