#include "core/core_assets.hpp"
#include "app/app_command_line.hpp"
#include "core/core_assets.hpp"
#include "app/app_panel_startup.hpp"
#include "core/core_d3d_context.hpp"
#include "core/core_overlay_manager.hpp"
#include "core/core_render_target.hpp"
#include "core/core_toast_overlay.hpp"
#include "core/core_vr_panel.hpp"
#include "desktop/desktop_capture.hpp"
#include "desktop/desktop_input.hpp"
#include "keyboard/keyboard_key_sound.hpp"
#include "keyboard/keyboard_controller.hpp"
#include "keyboard/keyboard_system_keyboard.hpp"
#include "media/media_controller.hpp"
#include "notify/notify_notification_server.hpp"
#include "notify/notify_toast_queue.hpp"
#include "panels/panels_config.hpp"
#include "preview/preview_window.hpp"
#include "ui/ui_localization.hpp"
#include "ui/ui_theme_library.hpp"
#include "ui/ui_host.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <windows.h>

#ifndef XROVERLAY_SOURCE_DIR
#define XROVERLAY_SOURCE_DIR L""
#endif

namespace {

std::atomic<bool> g_atomicRunning{true};
std::atomic<DWORD> g_atomicMainThreadId{0};

constexpr DWORD kDwPreviewIdleMs = 250;
constexpr auto kDurVrFrameInterval = std::chrono::milliseconds(8);
constexpr auto kDurAutosaveDelay = std::chrono::seconds(2);
constexpr std::string_view kSvSaveLayout = "layout_save_";
constexpr std::string_view kSvLoadLayout = "layout_load_";
constexpr std::string_view kSvToggleWindow = "window_toggle_";
constexpr std::string_view kSvAttachWorld = "attach_world_";
constexpr std::string_view kSvAttachLeft = "attach_left_";
constexpr std::string_view kSvAttachRight = "attach_right_";

BOOL WINAPI OnConsoleCtrl(DWORD dwCtrlType)
{
    switch (dwCtrlType) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        g_atomicRunning.store(false, std::memory_order_relaxed);
        PostThreadMessageW(g_atomicMainThreadId.load(std::memory_order_relaxed), WM_QUIT, 0, 0);
        return TRUE;
    default:
        return FALSE;
    }
}

std::filesystem::path ExecutableDirectory()
{
    std::wstring wstrBuffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD dwLength = GetModuleFileNameW(nullptr, wstrBuffer.data(), static_cast<DWORD>(wstrBuffer.size()));
        if (dwLength < wstrBuffer.size()) {
            wstrBuffer.resize(dwLength);
            break;
        }
        wstrBuffer.resize(wstrBuffer.size() * 2);
    }
    return std::filesystem::path{wstrBuffer}.parent_path();
}

bool InsideSourceTree()
{
    const std::filesystem::path objFrom = ExecutableDirectory();
    std::error_code objEc;
    const std::filesystem::path objSource = std::filesystem::weakly_canonical(std::filesystem::path{XROVERLAY_SOURCE_DIR}, objEc);
    const std::filesystem::path objRelative = std::filesystem::weakly_canonical(objFrom, objEc).lexically_relative(objSource);
    return !objSource.empty() && !objRelative.empty() && *objRelative.begin() != "..";
}

std::filesystem::path ResolveAsset(const std::filesystem::path& objRelative)
{
    std::error_code objEc;
    const std::array<std::filesystem::path, 3> rgCandidates{
        std::filesystem::current_path(objEc) / objRelative,
        ExecutableDirectory() / objRelative,
        InsideSourceTree() ? std::filesystem::path{XROVERLAY_SOURCE_DIR} / objRelative : std::filesystem::path{},
    };
    for (const std::filesystem::path& objCandidate : rgCandidates) {
        if (!objCandidate.empty() && std::filesystem::exists(objCandidate, objEc)) {
            return std::filesystem::absolute(objCandidate, objEc);
        }
    }
    return rgCandidates[1];
}

std::filesystem::path AssetPath(std::wstring_view wsvA, std::wstring_view wsvB = {})
{
    std::filesystem::path objRelative = std::filesystem::path{L"assets"} / wsvA;
    if (!wsvB.empty()) {
        objRelative /= wsvB;
    }
    return ResolveAsset(objRelative);
}

std::filesystem::path ResolveLayout(const std::string& strRequested)
{
    if (!strRequested.empty()) {
        return std::filesystem::absolute(std::filesystem::path{strRequested});
    }
    return AssetPath(L"layouts", L"main.xrui");
}


void Logf(const std::string& strLine)
{
    std::printf("%s\n", strLine.c_str());
    std::fflush(stdout);
}

std::filesystem::path ThemeMemoryFile()
{
    const std::filesystem::path objDir = panels::DefaultLayoutDirectory();
    return objDir.empty() ? std::filesystem::path{} : objDir.parent_path() / "theme.txt";
}

std::filesystem::path SteamVrInputManifest()
{
    const std::filesystem::path objOnDisk = AssetPath(L"input", L"actions.json");
    std::error_code objEc;
    if (std::filesystem::exists(objOnDisk, objEc)) {
        return objOnDisk;
    }
    const std::filesystem::path objLayouts = panels::DefaultLayoutDirectory();
    if (objLayouts.empty()) {
        return objOnDisk;
    }
    const std::filesystem::path objDir = objLayouts.parent_path() / "input";
    std::filesystem::create_directories(objDir, objEc);
    for (const std::string& strKey : assets::EmbeddedKeys()) {
        if (!strKey.starts_with("assets/input/")) {
            continue;
        }
        const std::filesystem::path objTarget = objDir / std::filesystem::path{strKey}.filename();
        const std::string strData = assets::Embedded(strKey).value_or(std::string{});
        if (assets::Read(objTarget) != strData) {
            std::ofstream(objTarget, std::ios::binary | std::ios::trunc) << strData;
        }
    }
    return objDir / "actions.json";
}

std::shared_ptr<ui::ThemeOverrides> SharedThemeOverrides()
{
    const std::filesystem::path objDir = panels::DefaultLayoutDirectory();
    return std::make_shared<ui::ThemeOverrides>(objDir.empty() ? std::filesystem::path{} : objDir.parent_path() / "themes");
}

std::string StartupTheme(const std::string& strRequested)
{
    if (!strRequested.empty()) {
        return strRequested;
    }
    const std::filesystem::path objFile = ThemeMemoryFile();
    std::string strName;
    if (!objFile.empty()) {
        std::ifstream objIn(objFile);
        std::getline(objIn, strName);
    }
    return ui::IsValidThemeName(strName) ? strName : std::string{};
}

void RememberTheme(const std::string& strName)
{
    const std::filesystem::path objFile = ThemeMemoryFile();
    if (!objFile.empty()) {
        std::error_code objEc;
        std::filesystem::create_directories(objFile.parent_path(), objEc);
        std::ofstream(objFile, std::ios::trunc) << strName << "\n";
    }
}

class Services final {
public:
    Services()
        : m_objServer(m_rgKPorts, [](const std::string& strMessage) {
              std::fprintf(stderr, "[notify] %s\n", strMessage.c_str());
              std::fflush(stderr);
          })
    {
        for (const unsigned short uPort : m_objServer.BoundPorts()) {
            Logf("[notify] listening for JSON notifications on udp://127.0.0.1:" + std::to_string(uPort));
        }
        m_strLocale = ui::SystemLocale();
        LoadLanguage();
    }

    void AddThemed(UiHost& objHost) { m_vecThemed.push_back(&objHost); }

    void Attach(UiHost& objHost, std::function<void(const ui::ActionEvent&)> fnExtra)
    {
        objHost.SetActionHandler([this, extra = std::move(fnExtra)](const ui::ActionEvent& objEvent) {
            if (const std::string strTheme = ui::ThemeFromAction(objEvent.action); !strTheme.empty()) {
                for (UiHost* pOther : m_vecThemed) {
                    static_cast<void>(pOther->SetTheme(strTheme));
                }
                RememberTheme(strTheme);
            }
            media::Command eCommand{};
            if (media::ParseAction(objEvent.action, eCommand)) {
                m_objMedia.Send(eCommand);
            }
            if (objEvent.action == "reload") {
                LoadLanguage();
            }
            if (extra) {
                extra(objEvent);
            }
        });
        objHost.Document().SetTranslations(m_objTranslations);
        objHost.Document().SetVariable("language", m_strLocale);
        Publish(objHost, m_objMedia.Snapshot());
        m_vecHosts.push_back(&objHost);
        try {
            AddThemed(objHost);
        } catch (...) {
            m_vecHosts.pop_back();
            throw;
        }
    }

    void Pump()
    {
        const unsigned uGeneration = m_objMedia.Generation();
        if (uGeneration != m_uMediaGeneration) {
            m_uMediaGeneration = uGeneration;
            const media::MediaState objState = m_objMedia.Snapshot();
            for (UiHost* pHost : m_vecHosts) {
                Publish(*pHost, objState);
            }
        }
    }

    void SetAll(std::string_view svName, const ui::VarValue& objValue)
    {
        for (UiHost* pHost : m_vecHosts) {
            pHost->Document().SetVariable(svName, objValue);
        }
    }

    [[nodiscard]] std::vector<notify::Notification> PollNotifications()
    {
        std::vector<notify::Notification> vecReceived = m_objServer.Poll();
        for (const notify::Notification& objN : vecReceived) {
            Logf("[notify] " + (objN.source.empty() ? std::string{} : "[" + objN.source + "] ") + objN.title + (objN.body.empty() ? "" : ": " + objN.body));
        }
        return vecReceived;
    }

private:
    static constexpr std::array<unsigned short, 2> m_rgKPorts{notify::kDefaultPort, notify::kXsCompatiblePort};

    void LoadLanguage()
    {
        std::vector<std::string> vecLoaded;
        m_objTranslations = ui::LoadTranslations(AssetPath(L"lang"), m_strLocale, &vecLoaded);
        std::string strFiles;
        for (const std::string& strName : vecLoaded) {
            strFiles += (strFiles.empty() ? "" : ", ") + strName + ".json";
        }
        Logf("[lang] locale " + m_strLocale + " (" + (strFiles.empty() ? std::string{"no translation files found"} : strFiles) + ")");
        for (UiHost* pHost : m_vecHosts) {
            pHost->Document().SetTranslations(m_objTranslations);
        }
    }

    static void Publish(UiHost& objHost, const media::MediaState& objState)
    {
        const media::Labels objLabels = media::MakeLabels(objState);
        objHost.Document().SetVariable("media_title", objLabels.title);
        objHost.Document().SetVariable("media_artist", objLabels.artist);
        objHost.Document().SetVariable("media_play", objLabels.playButton);
    }

    notify::NotificationServer m_objServer;
    media::MediaController m_objMedia;
    unsigned m_uMediaGeneration = 0;
    std::vector<UiHost*> m_vecHosts;
    std::vector<UiHost*> m_vecThemed;
    ui::TranslationTable m_objTranslations;
    std::string m_strLocale;
};

int RunPreview(const std::filesystem::path& objLayout, const std::string& strTheme)
{
    D3DContext objD3d;
    UiHost::Options objHostOptions;
    objHostOptions.theme = StartupTheme(strTheme);
    objHostOptions.themeDirectory = AssetPath(L"themes");
    objHostOptions.overrides = SharedThemeOverrides();
    UiHost objHost(objD3d, objLayout, objHostOptions);

    Services objServices;
    objServices.Attach(objHost, [](const ui::ActionEvent& objEvent) {
        const std::string& strA = objEvent.action;
        if (strA == "recenter" || strA == "grid_view" || strA.starts_with("layout_") || strA.starts_with("attach_") || strA.starts_with("window_toggle_") || strA == "curve_changed" ||
            strA == "block_input_changed") {
            Logf("[preview] '" + strA + "' only affects panels in SteamVR");
        }
    });

    PreviewWindow objWindow(objD3d, objHost, PreviewWindow::Options{});
    Logf("XROverlay preview: " + objLayout.string() +
         "\nEdit and save the layout to hot-reload. Right-click, middle-click and long-press work too. Esc or Ctrl+C to quit.");
    return objWindow.Run(objHost.WaitHandle(), kDwPreviewIdleMs, [&] {
        if (objHost.QuitRequested()) {
            objWindow.Close();
            return false;
        }
        static_cast<void>(objServices.PollNotifications());
        objServices.Pump();
        return objHost.Tick();
    });
}

struct UiPanel {
    std::unique_ptr<OffscreenTarget> m_pTarget;
    std::unique_ptr<UiHost> m_pHost;
    std::unique_ptr<VrPanel> m_pPanel;
};

struct DesktopPanel {
    std::unique_ptr<desktop::DesktopCapture> m_pCapture;
    std::unique_ptr<desktop::DesktopInput> m_pInput;
    std::unique_ptr<VrPanel> m_pPanel;
};

std::string ReadFile(const std::filesystem::path& objPath)
{
    return assets::Read(objPath).value_or(std::string{});
}

struct KeyboardPanel {
    std::unique_ptr<keyboard::KeyboardController> m_pController;
    std::unique_ptr<keyboard::KeySound> m_pSound;
    std::unique_ptr<OffscreenTarget> m_pTarget;
    std::unique_ptr<UiHost> m_pHost;
    std::unique_ptr<VrPanel> m_pPanel;
    keyboard::Config m_objConfig;
    HKL m_hHkl = nullptr;
    bool m_bCaps = false;
};

panels::LayoutState Snapshot(const std::vector<VrPanel*>& vecAll)
{
    panels::LayoutState objLayout;
    for (const VrPanel* pP : vecAll) {
        objLayout[pP->Id()] = pP->State();
    }
    return objLayout;
}

void Apply(const panels::LayoutState& objLayout, const std::vector<VrPanel*>& vecAll)
{
    for (VrPanel* pP : vecAll) {
        if (const auto itIt = objLayout.find(pP->Id()); itIt != objLayout.end()) {
            pP->ApplyState(itIt->second);
        }
    }
}

int RunVr(const app::Options& objOptions)
{
    panels::ConfigResult objConfig = panels::LoadPanelConfig(AssetPath(L"panels.json"));
    if (!objConfig.error.empty()) {
        std::fprintf(stderr, "[panels] %s: using the dashboard only\n", objConfig.error.c_str());
        panels::PanelSpec objDashboard;
        objDashboard.id = "dashboard";
        objDashboard.title = "XROverlay";
        objDashboard.layout = AssetPath(L"layouts", L"main.xrui");
        objDashboard.anchor = panels::Anchor::LeftWrist;
        objDashboard.widthMeters = 0.2f;
        objConfig.panels = {objDashboard};
    }
    for (panels::PanelSpec& objSpec : objConfig.panels) {
        if (objSpec.id == "dashboard") {
            if (!objOptions.layoutPath.empty()) {
                objSpec.layout = ResolveLayout(objOptions.layoutPath);
            }
            if (objOptions.world) {
                objSpec.anchor = panels::Anchor::World;
                objSpec.widthMeters = xr::kDefaultPlacement.widthMeters;
                objSpec.pose = xr::StandingTransform(xr::kDefaultPlacement);
            }
        }
    }

    OverlayManager objOverlay(SteamVrInputManifest());
    D3DContext objD3d(objOverlay.AdapterIndex());
    objOverlay.InitCursor(objD3d.Device(), objD3d.Context());
    Services objServices;

    const std::filesystem::path objLayoutDir = panels::DefaultLayoutDirectory();
    const auto fnSlotPath = [&](std::string_view svName) { return objLayoutDir / (std::string{svName} + ".json"); };

    std::vector<std::unique_ptr<UiPanel>> vecUiPanels;
    std::vector<std::unique_ptr<DesktopPanel>> vecDesktopPanels;
    std::vector<std::unique_ptr<KeyboardPanel>> vecKeyboards;
    std::vector<VrPanel*> vecAll;
    UiHost* pDashboard = nullptr;
    VrPanel* pDesktopVr = nullptr;
    bool bQuit = false;
    bool bRecenterRequested = false;
    bool bGridRequested = false;
    std::string strPendingSave;
    std::string strPendingLoad;
    std::vector<ui::ActionEvent> vecPendingWindows;

    const auto fnHandler = [&](const ui::ActionEvent& objEvent) {
        const std::string& strA = objEvent.action;
        if (strA == "recenter") {
            bRecenterRequested = true;
        } else if (strA == "grid_view") {
            bGridRequested = true;
        } else if (strA == "quit") {
            bQuit = true;
        } else if (strA.starts_with(kSvSaveLayout)) {
            strPendingSave = "slot" + strA.substr(kSvSaveLayout.size());
        } else if (strA.starts_with(kSvLoadLayout)) {
            strPendingLoad = "slot" + strA.substr(kSvLoadLayout.size());
        } else if (strA == "block_input_changed") {
            objOverlay.SetInputBlocking(objEvent.value != 0.0);
            objServices.SetAll("block_input", objEvent.value);
        } else if (strA == "haptics_changed") {
            objOverlay.SetHaptics(objEvent.value != 0.0);
            objServices.SetAll("haptics", objEvent.value);
        } else if (strA.starts_with(kSvToggleWindow) || strA.starts_with("attach_")) {
            vecPendingWindows.push_back(objEvent);
        } else if (strA == "curve_changed" && pDesktopVr) {
            pDesktopVr->SetCurvature(static_cast<float>(objEvent.value));
        }
    };

    UiHost::Options objHostOptions;
    objHostOptions.theme = StartupTheme(objOptions.theme);
    objHostOptions.themeDirectory = AssetPath(L"themes");
    objHostOptions.overrides = SharedThemeOverrides();
    for (const panels::PanelSpec& objSpec : objConfig.panels) {
        try {
            if (objSpec.kind == panels::PanelKind::Ui) {
                auto objP = std::make_unique<UiPanel>();
                objP->m_pTarget = std::make_unique<OffscreenTarget>(objD3d.Device(), objD3d.Context(), objSpec.pixelWidth, objSpec.pixelHeight);
                objP->m_pHost = std::make_unique<UiHost>(objP->m_pTarget->Target(), objSpec.layout, objHostOptions);
                UiHost* pHost = objP->m_pHost.get();
                app::InstallPanel(std::move(objP), vecUiPanels, vecAll,
                                  [&](UiPanel& objPanel) { return std::make_unique<VrPanel>(objSpec, objPanel.m_pHost.get()); },
                                  [&](UiPanel& objPanel) { objServices.Attach(*objPanel.m_pHost, fnHandler); });
                if (objSpec.id == "dashboard") {
                    pDashboard = pHost;
                }
            } else if (objSpec.kind == panels::PanelKind::Keyboard) {
                auto objP = std::make_unique<KeyboardPanel>();
                std::string strError;
                objP->m_objConfig = keyboard::ParseConfig(ReadFile(AssetPath(L"keyboard.json")), &strError);
                if (!strError.empty()) {
                    std::fprintf(stderr, "[keyboard] %s\n", strError.c_str());
                }
                objP->m_hHkl = keyboard::ResolveLayout(objP->m_objConfig.forceLayout);
                const keyboard::LayoutInfo objInfo = keyboard::DescribeLayout(objP->m_hHkl);
                const bool bIso = objP->m_objConfig.iso.value_or(objInfo.iso);
                if (objP->m_objConfig.sounds) {
                    std::string strSoundError;
                    const std::filesystem::path objFile = objP->m_objConfig.soundFile.empty() ? std::filesystem::path{} : AssetPath(L"sounds", std::filesystem::path{objP->m_objConfig.soundFile}.wstring());
                    objP->m_pSound = std::make_unique<keyboard::KeySound>(objFile, objP->m_objConfig.volume, &strSoundError);
                    if (!strSoundError.empty()) {
                        std::fprintf(stderr, "[keyboard] %s\n", strSoundError.c_str());
                    }
                }
                KeyboardPanel* pRaw = objP.get();
                objP->m_pController = std::make_unique<keyboard::KeyboardController>(
                    bIso, keyboard::LabelsFor(objP->m_hHkl), objP->m_objConfig.labels, [](std::span<const keyboard::Stroke> spS) { keyboard::Inject(spS); },
                    [pRaw] {
                        if (pRaw->m_pSound) {
                            pRaw->m_pSound->Play();
                        }
                    });
                objP->m_pController->SetLayout(keyboard::LabelsFor(objP->m_hHkl), objInfo.name);
                objP->m_bCaps = keyboard::CapsLockOn();
                objP->m_pController->SyncCaps(objP->m_bCaps);
                std::filesystem::path objXrui = (objLayoutDir.empty() ? std::filesystem::temp_directory_path() : objLayoutDir.parent_path()) / "keyboard.xrui";
                std::error_code objEc;
                std::filesystem::create_directories(objXrui.parent_path(), objEc);
                std::ofstream(objXrui, std::ios::binary | std::ios::trunc) << objP->m_pController->Xrui();
                objP->m_pTarget = std::make_unique<OffscreenTarget>(objD3d.Device(), objD3d.Context(), objSpec.pixelWidth, objSpec.pixelHeight);
                UiHost::Options objKbOptions = objHostOptions;
                objKbOptions.liveClock = false;
                objP->m_pHost = std::make_unique<UiHost>(objP->m_pTarget->Target(), objXrui, objKbOptions);
                objP->m_pHost->SetActionHandler([pRaw](const ui::ActionEvent& objEvent) {
                    if (pRaw->m_pController->HandleAndPublish(objEvent, pRaw->m_pHost->Document()) && pRaw->m_pController->TakeHide()) {
                        pRaw->m_pPanel->SetVisible(false);
                    }
                });
                objP->m_pController->Publish(objP->m_pHost->Document());
                const std::string strMessage = "[keyboard] layout " + objInfo.name + (bIso ? " (ISO)" : " (ANSI)") +
                                            (objP->m_pSound ? (objP->m_pSound->Custom() ? ", custom sound" : ", click sound") : ", silent");
                app::InstallPanel(std::move(objP), vecKeyboards, vecAll,
                                  [&](KeyboardPanel& objPanel) { return std::make_unique<VrPanel>(objSpec, objPanel.m_pHost.get()); },
                                  [&](KeyboardPanel& objPanel) { objServices.AddThemed(*objPanel.m_pHost); });
                Logf(strMessage);
            } else {
                auto objP = std::make_unique<DesktopPanel>();
                objP->m_pCapture = std::make_unique<desktop::DesktopCapture>(objD3d.Device(), objD3d.Context(), objSpec.monitor);
                objP->m_pInput = std::make_unique<desktop::DesktopInput>(objP->m_pCapture->MonitorBounds());
                const std::string strMessage = "[panels] desktop panel '" + objSpec.id + "' mirrors monitor " + std::to_string(objSpec.monitor) +
                                            " (" + std::to_string(objP->m_pCapture->Width()) + "x" + std::to_string(objP->m_pCapture->Height()) + ")";
                DesktopPanel& objInstalled = app::InstallPanel(std::move(objP), vecDesktopPanels, vecAll,
                                                           [&](DesktopPanel& objPanel) { return std::make_unique<VrPanel>(objSpec, objPanel.m_pInput.get()); },
                                                           [](DesktopPanel&) {});
                pDesktopVr = objInstalled.m_pPanel.get();
                Logf(strMessage);
            }
        } catch (const std::exception& objE) {
            std::fprintf(stderr, "[panels] skipping panel '%s': %s\n", objSpec.id.c_str(), objE.what());
        }
    }
    if (vecAll.empty()) {
        throw std::runtime_error("no panels could be created");
    }

    if (objLayoutDir.empty()) {
        std::fprintf(stderr, "[layout] no AppData folder: layouts will not be saved\n");
    } else if (const auto optSaved = panels::LoadLayout(fnSlotPath("last"))) {
        Apply(*optSaved, vecAll);
        Logf("[layout] restored " + fnSlotPath("last").string());
    }

    if (pDashboard) {
        objOverlay.SetInputBlocking(pDashboard->Document().Number("block_input", 0.0) != 0.0);
        objOverlay.SetHaptics(pDashboard->Document().Number("haptics", 1.0) != 0.0);
    }
    const auto fnSyncDesktopVars = [&] {
        if (pDesktopVr) {
            objServices.SetAll("desktop_visible", pDesktopVr->Visible() ? 1.0 : 0.0);
            objServices.SetAll("desktop_curve", static_cast<double>(pDesktopVr->Curvature()));
        }
        for (VrPanel* pP : vecAll) {
            objServices.SetAll("vis_" + pP->Id(), pP->Visible() ? 1.0 : 0.0);
        }
    };
    fnSyncDesktopVars();

    objOverlay.SetScrollHandler([&](VrPanel& objPanel, float fNotches) {
        for (auto& objD : vecDesktopPanels) {
            if (objD->m_pPanel.get() == &objPanel) {
                objD->m_pInput->Scroll(fNotches);
            }
        }
    });

    OffscreenTarget objToastTarget(objD3d.Device(), objD3d.Context(), ToastOverlay::kWidth, ToastOverlay::kHeight);
    UiHost::Options objToastOptions = objHostOptions;
    objToastOptions.liveClock = false;
    UiHost objToastHost(objToastTarget.Target(), AssetPath(L"layouts", L"toast.xrui"), objToastOptions);
    ToastOverlay objToastOverlay;
    objServices.AddThemed(objToastHost);
    notify::ToastQueue objToasts;

    auto tpLastFrame = std::chrono::steady_clock::now();
    std::optional<std::chrono::steady_clock::time_point> tpAutosaveAt;
    const auto fnSave = [&](const std::string& strSlot) {
        std::string strError;
        if (!objLayoutDir.empty() && panels::SaveLayout(fnSlotPath(strSlot), Snapshot(vecAll), &strError)) {
            if (strSlot != "last") {
                Logf("[layout] saved " + fnSlotPath(strSlot).string());
            }
        } else if (!strError.empty()) {
            std::fprintf(stderr, "[layout] %s\n", strError.c_str());
        }
    };

    while (g_atomicRunning.load(std::memory_order_relaxed) && !bQuit && objOverlay.PumpEvents()) {
        const auto tpNow = std::chrono::steady_clock::now();
        const float fDt = std::min(std::chrono::duration<float>(tpNow - tpLastFrame).count(), 0.1f);
        tpLastFrame = tpNow;

        objServices.Pump();

        if (bRecenterRequested) {
            bRecenterRequested = false;
            objOverlay.ResetPointer();
            objOverlay.Recenter(vecAll);
        }
        if (bGridRequested) {
            bGridRequested = false;
            objOverlay.ResetPointer();
            objOverlay.GridView(vecAll);
        }
        for (const ui::ActionEvent& objEvent : std::exchange(vecPendingWindows, {})) {
            const std::string_view svAction = objEvent.action;
            const auto fnFind = [&](std::string_view svId) -> VrPanel* {
                for (VrPanel* pP : vecAll) {
                    if (pP->Id() == svId) {
                        return pP;
                    }
                }
                return nullptr;
            };
            objOverlay.ResetPointer();
            if (svAction.starts_with(kSvToggleWindow)) {
                if (VrPanel* pP = fnFind(svAction.substr(kSvToggleWindow.size()))) {
                    pP->SetVisible(objEvent.value != 0.0);
                }
            } else if (svAction.starts_with(kSvAttachWorld)) {
                if (VrPanel* pP = fnFind(svAction.substr(kSvAttachWorld.size()))) {
                    objOverlay.Detach(*pP);
                }
            } else if (svAction.starts_with(kSvAttachLeft) || svAction.starts_with(kSvAttachRight)) {
                const bool bLeft = svAction.starts_with(kSvAttachLeft);
                if (VrPanel* pP = fnFind(svAction.substr(bLeft ? kSvAttachLeft.size() : kSvAttachRight.size()))) {
                    pP->SetAnchor(bLeft ? panels::Anchor::LeftWrist : panels::Anchor::RightWrist);
                    pP->SetWidth(std::min(pP->WidthMeters(), 0.3f));
                    pP->SetVisible(true);
                }
            }
            tpAutosaveAt = tpNow + kDurAutosaveDelay;
        }
        fnSyncDesktopVars();
        if (!strPendingSave.empty()) {
            fnSave(strPendingSave);
            strPendingSave.clear();
        }
        if (!strPendingLoad.empty()) {
            std::string strError;
            if (const auto optLayout = panels::LoadLayout(fnSlotPath(strPendingLoad), &strError)) {
                objOverlay.ResetPointer();
                Apply(*optLayout, vecAll);
                fnSyncDesktopVars();
                Logf("[layout] loaded " + fnSlotPath(strPendingLoad).string());
            } else {
                std::fprintf(stderr, "[layout] %s\n", strError.c_str());
            }
            strPendingLoad.clear();
        }

        objOverlay.Update(vecAll, fDt);
        if (objOverlay.TakeLayoutChanged()) {
            tpAutosaveAt = tpNow + kDurAutosaveDelay;
        }
        if (tpAutosaveAt && tpNow >= *tpAutosaveAt) {
            tpAutosaveAt.reset();
            fnSave("last");
        }

        for (auto& objD : vecDesktopPanels) {
            if (objD->m_pPanel->Visible() && (objD->m_pPanel->Alpha() > 0.0f || !objD->m_pPanel->HasTexture()) && objD->m_pCapture->Poll()) {
                objD->m_pPanel->Submit(objD->m_pCapture->Texture(), objD->m_pCapture->Width(), objD->m_pCapture->Height());
            }
        }

        for (auto& objP : vecUiPanels) {
            if (objP->m_pHost->QuitRequested()) {
                bQuit = true;
            }
            if (objP->m_pHost->Tick() || !objP->m_pPanel->HasTexture()) {
                objP->m_pPanel->Submit(objP->m_pTarget->Texture(), objP->m_pTarget->Target().width, objP->m_pTarget->Target().height);
            }
        }
        for (const auto& objKb : vecKeyboards) {
            if (objKb->m_pPanel->Visible() && objKb->m_objConfig.forceLayout == "auto") {
                if (const HKL hActive = keyboard::ActiveLayout(); hActive != objKb->m_hHkl) {
                    objKb->m_hHkl = hActive;
                    objKb->m_pController->SetLayout(keyboard::LabelsFor(hActive), keyboard::DescribeLayout(hActive).name);
                    objKb->m_pController->Publish(objKb->m_pHost->Document());
                }
            }
            if (const bool bCaps = keyboard::CapsLockOn(); bCaps != objKb->m_bCaps) {
                objKb->m_bCaps = bCaps;
                objKb->m_pController->SyncCaps(bCaps);
                objKb->m_pController->Publish(objKb->m_pHost->Document());
            }
            if (objKb->m_pHost->Tick() || !objKb->m_pPanel->HasTexture()) {
                objKb->m_pPanel->Submit(objKb->m_pTarget->Texture(), objKb->m_pTarget->Target().width, objKb->m_pTarget->Target().height);
            }
        }
        for (notify::Notification& objN : objServices.PollNotifications()) {
            objToasts.Push(std::move(objN));
        }
        if (objToasts.Update(fDt)) {
            if (const notify::Notification* pCurrent = objToasts.Current()) {
                objToastHost.Document().SetVariable("toast_title", pCurrent->title);
                objToastHost.Document().SetVariable("toast_body", pCurrent->body);
                objToastHost.Document().SetVariable("toast_source", pCurrent->source);
            }
        }
        if (objToastHost.Tick()) {
            objToastOverlay.Submit(objToastTarget.Texture());
        }
        objToastOverlay.SetAlpha(objToasts.Alpha());

        std::this_thread::sleep_until(tpNow + kDurVrFrameInterval);
    }
    objOverlay.ResetPointer();
    fnSave("last");
    return 0;
}

}

int main(int iArgc, char** pArgv)
{
    const std::vector<std::string_view> vecArgs(pArgv + (iArgc > 0 ? 1 : 0), pArgv + iArgc);
    const app::ParseResult objParsed = app::ParseCommandLine(vecArgs);
    const std::string_view svUsage = app::Usage();

    if (!objParsed.Ok()) {
        std::fprintf(stderr, "XROverlay: %s\n%.*s", objParsed.error.c_str(), static_cast<int>(svUsage.size()), svUsage.data());
        return 2;
    }
    if (objParsed.options.showHelp) {
        std::printf("%.*s", static_cast<int>(svUsage.size()), svUsage.data());
        return 0;
    }

    g_atomicMainThreadId.store(GetCurrentThreadId(), std::memory_order_relaxed);
    SetConsoleCtrlHandler(OnConsoleCtrl, TRUE);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    try {
        if (objParsed.options.mode == app::RunMode::Preview) {
            return RunPreview(ResolveLayout(objParsed.options.layoutPath), objParsed.options.theme);
        }
        return RunVr(objParsed.options);
    } catch (const std::exception& objE) {
        std::fprintf(stderr, "XROverlay: %s\n", objE.what());
        return 1;
    }
}
