#pragma once

#include "core/core_d3d_context.hpp"
#include "core/core_interaction.hpp"
#include "ui/ui_file_watcher.hpp"
#include "ui/ui_theme_library.hpp"
#include "ui/ui_document.hpp"
#include "ui/ui_renderer.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <windows.h>

class UiHost final : public xr::PointerSink {
public:
    struct Options {
        bool log = true;
        bool liveClock = true;
        std::string theme;
        std::filesystem::path themeDirectory;
        std::shared_ptr<ui::ThemeOverrides> overrides;
    };

    UiHost(const RenderTarget& objTarget, std::filesystem::path objLayoutPath, const Options& objOptions);
    UiHost(const D3DContext& objD3d, std::filesystem::path objLayoutPath, const Options& objOptions) : UiHost(objD3d.Target(), std::move(objLayoutPath), objOptions) {}
    UiHost(const D3DContext& objD3d, std::filesystem::path objLayoutPath) : UiHost(objD3d.Target(), std::move(objLayoutPath), Options{}) {}

    UiHost(const UiHost&) = delete;
    UiHost& operator=(const UiHost&) = delete;
    UiHost(UiHost&&) = delete;
    UiHost& operator=(UiHost&&) = delete;
    ~UiHost() override = default;

    [[nodiscard]] bool Tick();
    [[nodiscard]] HANDLE WaitHandle() const noexcept { return m_objWatcher.WaitHandle(); }
    [[nodiscard]] bool QuitRequested() const noexcept { return m_bQuit; }
    [[nodiscard]] ui::UiDocument& Document() noexcept { return m_objDocument; }
    [[nodiscard]] const ui::UiDocument& Document() const noexcept { return m_objDocument; }
    [[nodiscard]] const UiRenderer& Renderer() const noexcept { return m_objRenderer; }
    [[nodiscard]] unsigned ReloadCount() const noexcept { return m_uReloads; }

    bool SetTheme(const std::string& strName);
    [[nodiscard]] ui::ThemeLibrary& Themes() noexcept { return m_objThemes; }
    void SetActionHandler(std::function<void(const ui::ActionEvent&)> fnHandler);

    void PointerMove(xr::Uv uvUv) override { m_objDocument.PointerMove(uvUv); }
    void PointerDown(xr::Uv uvUv) override { m_objDocument.PointerDown(uvUv); }
    void PointerUp(xr::Uv uvUv) override { m_objDocument.PointerUp(uvUv); }
    void PointerLeave() override { m_objDocument.PointerLeave(); }
    void PointerAltClick(xr::Uv uvUv, xr::AltButton eButton) override { m_objDocument.PointerAltClick(uvUv, eButton); }
    void PointerLongPress(xr::Uv uvUv) override { m_objDocument.PointerLongPress(uvUv); }

private:
    void Reload();
    void PublishTheme();
    bool ConfigureTheme(const ui::ActionEvent& objEvent);
    void OnAction(const ui::ActionEvent& objEvent);

    std::filesystem::path m_objPath;
    Options m_objOptions;
    ui::UiDocument m_objDocument;
    UiRenderer m_objRenderer;
    FileWatcher m_objWatcher;
    ui::ThemeLibrary m_objThemes;
    DirectoryWatcher m_objThemeWatcher;
    unsigned m_uOverridesSeen = 0;
    std::optional<double> m_optPendingRadius;
    std::function<void(const ui::ActionEvent&)> m_fnHandler;
    bool m_bReloadRequested = false;
    bool m_bQuit = false;
    unsigned m_uReloads = 0;
};
