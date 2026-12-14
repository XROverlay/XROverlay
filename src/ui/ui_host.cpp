#include "ui/ui_host.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <format>
#include <system_error>

UiHost::UiHost(const RenderTarget& objTarget, std::filesystem::path objLayoutPath, const Options& objOptions)
    : m_objPath(std::move(objLayoutPath)),
      m_objOptions(objOptions),
      m_objDocument(static_cast<float>(objTarget.width), static_cast<float>(objTarget.height)),
      m_objRenderer(objTarget),
      m_objWatcher(m_objPath),
      m_objThemes(objOptions.themeDirectory.empty() ? ui::DefaultThemeDirectory(m_objPath) : objOptions.themeDirectory, objOptions.overrides),
      m_objThemeWatcher(m_objThemes.Directory())
{
    m_objDocument.SetThemeResolver([this](std::string_view svName, std::string& strError) { return m_objThemes.Get(svName, strError); });
    m_objDocument.SetForcedTheme(m_objOptions.theme);
    m_objDocument.SetActionHandler([this](const ui::ActionEvent& objEvent) { OnAction(objEvent); });
    m_objDocument.SetVariable("last_action", std::string{"none"});
    Reload();
}

bool UiHost::SetTheme(const std::string& strName)
{
    if (strName == m_objDocument.ActiveTheme()) {
        return true;
    }
    const bool bOk = m_objDocument.SetTheme(strName);
    if (bOk) {
        PublishTheme();
    }
    if (m_objOptions.log) {
        if (bOk) {
            std::printf("[ui] theme %s\n", strName.c_str());
        } else {
            std::fprintf(stderr, "[ui] %s\n", m_objDocument.LastError()->message.c_str());
        }
        std::fflush(stdout);
    }
    return bOk;
}

void UiHost::PublishTheme()
{
    const std::string& strActive = m_objDocument.ActiveTheme();
    for (const std::string& strName : m_objThemes.Names()) {
        m_objDocument.SetVariable("sel_" + strName, strName == strActive ? 1.0 : 0.0);
    }
    std::string strError;
    const lang::Theme* pTheme = strActive.empty() ? nullptr : m_objThemes.Get(strActive, strError);
    if (!pTheme) {
        return;
    }
    m_objDocument.SetVariable("theme_name", pTheme->name);
    const lang::Value* pRadius = pTheme->Token("radius_control");
    const lang::Value* pBorder = pTheme->Token("border_width");
    m_objDocument.SetVariable("cfg_radius", pRadius && pRadius->kind == lang::ValueKind::Number ? pRadius->number : 0.0);
    m_objDocument.SetVariable("cfg_borders", pBorder && pBorder->kind == lang::ValueKind::Number && pBorder->number > 0.0 ? 1.0 : 0.0);
}

bool UiHost::ConfigureTheme(const ui::ActionEvent& objEvent)
{
    ui::ThemeOverrides* pOverrides = m_objThemes.Overrides();
    const std::string& strActive = m_objDocument.ActiveTheme();
    if (!pOverrides || strActive.empty()) {
        return false;
    }
    const std::string& strA = objEvent.action;
    std::string strError;
    if (strA == "theme_reset") {
        pOverrides->Reset(strActive);
    } else if (strA.starts_with("theme_accent_")) {
        const lang::Theme* pBase = m_objThemes.Base(strActive, strError);
        const lang::Value* pSwatch = pBase ? pBase->Token("swatch_" + strA.substr(13)) : nullptr;
        if (!pSwatch || pSwatch->kind != lang::ValueKind::Color) {
            return false;
        }
        const std::uint32_t uC = pSwatch->color;
        const float fLuminance = 0.2126f * static_cast<float>((uC >> 24) & 0xFF) + 0.7152f * static_cast<float>((uC >> 16) & 0xFF) +
                                0.0722f * static_cast<float>((uC >> 8) & 0xFF);
        pOverrides->Set(strActive, "accent", *pSwatch);
        pOverrides->Set(strActive, "bg_active", *pSwatch);
        pOverrides->Set(strActive, "text_on_accent", ui::ColorToken(fLuminance > 150.0f ? 0x101014FFu : 0xFFFFFFFFu));
    } else if (strA == "theme_radius_changed") {
        m_optPendingRadius = std::clamp(std::round(objEvent.value), 0.0, 40.0);
        if (m_objDocument.IsDragging()) {
            return true;
        }
        const double dR = *std::exchange(m_optPendingRadius, std::nullopt);
        pOverrides->Set(strActive, "radius_control", ui::NumberToken(dR));
        pOverrides->Set(strActive, "radius_tab", ui::NumberToken(dR));
        pOverrides->Set(strActive, "radius_panel", ui::NumberToken(dR == 0.0 ? 0.0 : dR + 4.0));
    } else if (strA == "theme_borders_changed") {
        if (objEvent.value != 0.0) {
            const lang::Theme* pBase = m_objThemes.Base(strActive, strError);
            const lang::Value* pWidth = pBase ? pBase->Token("border_width") : nullptr;
            if (pWidth && pWidth->kind == lang::ValueKind::Number && pWidth->number > 0.0) {
                pOverrides->Clear(strActive, "border_width");
            } else {
                pOverrides->Set(strActive, "border_width", ui::NumberToken(1.0));
            }
        } else {
            pOverrides->Set(strActive, "border_width", ui::NumberToken(0.0));
        }
    } else {
        return false;
    }
    m_bReloadRequested = true;
    return true;
}

void UiHost::SetActionHandler(std::function<void(const ui::ActionEvent&)> fnHandler)
{
    m_fnHandler = std::move(fnHandler);
}

void UiHost::Reload()
{
    const bool bHadContent = m_objDocument.HasContent();
    std::error_code objEc;
    if (bHadContent && std::filesystem::file_size(m_objPath, objEc) == 0 && !objEc) {
        return;
    }
    if (m_objDocument.LoadFile(m_objPath)) {
        ++m_uReloads;
        PublishTheme();
        if (m_objOptions.log) {
            std::printf("[ui] %s %s\n", bHadContent ? "reloaded" : "loaded", m_objPath.string().c_str());
            std::fflush(stdout);
        }
        return;
    }
    const lang::Diagnostic& errError = *m_objDocument.LastError();
    if (errError.line == 0) {
        m_bReloadRequested = true;
    }
    if (m_objOptions.log) {
        std::fprintf(stderr, "[ui] %s (%s)\n", lang::FormatDiagnostic(m_objPath.string(), errError).c_str(),
                     bHadContent ? "keeping last valid layout" : "showing placeholder");
        std::fflush(stderr);
    }
}

void UiHost::OnAction(const ui::ActionEvent& objEvent)
{
    if (m_objOptions.log) {
        std::printf("[ui] action '%s' from '%s' value=%.3f\n", objEvent.action.c_str(), objEvent.widgetId.empty() ? "?" : objEvent.widgetId.c_str(),
                    objEvent.value);
        std::fflush(stdout);
    }
    m_objDocument.SetVariable("last_action", objEvent.action);
    if (objEvent.action == "quit") {
        m_bQuit = true;
    } else if (objEvent.action == "reload") {
        m_bReloadRequested = true;
    } else if (const std::string strTheme = ui::ThemeFromAction(objEvent.action); !strTheme.empty()) {
        SetTheme(strTheme);
    } else {
        ConfigureTheme(objEvent);
    }
    if (m_fnHandler) {
        m_fnHandler(objEvent);
    }
}

bool UiHost::Tick()
{
    if (m_optPendingRadius && !m_objDocument.IsDragging()) {
        ConfigureTheme({"theme_radius_changed", "", *m_optPendingRadius});
    }
    const bool bThemeChanged = m_objThemeWatcher.Poll();
    if (bThemeChanged) {
        m_objThemes.Invalidate();
    }
    bool bOverridesChanged = false;
    if (ui::ThemeOverrides* pOverrides = m_objThemes.Overrides(); pOverrides && pOverrides->Generation() != m_uOverridesSeen) {
        m_uOverridesSeen = pOverrides->Generation();
        bOverridesChanged = true;
    }
    const bool bChanged = m_objWatcher.Poll() || bThemeChanged || bOverridesChanged;
    if (bChanged || m_bReloadRequested) {
        m_bReloadRequested = false;
        Reload();
    }

    if (m_objOptions.liveClock) {
        SYSTEMTIME objNow{};
        GetLocalTime(&objNow);
        m_objDocument.SetVariable("time", std::format("{:02}:{:02}", objNow.wHour, objNow.wMinute));
    }

    if (!m_objDocument.HasContent() || !m_objDocument.NeedsRender()) {
        return false;
    }
    m_objRenderer.SetFontFamily(m_objDocument.FontFamily());
    m_objDocument.UpdateLayout(m_objRenderer.Measurer());
    m_objRenderer.Render(m_objDocument);
    m_objDocument.MarkRendered();
    return true;
}
