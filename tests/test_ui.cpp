#include "test_framework.hpp"
#include "test_support.hpp"

#include "core/core_d3d_context.hpp"
#include "preview/preview_window.hpp"
#include "ui/ui_file_watcher.hpp"
#include "ui/ui_document.hpp"
#include "ui/ui_host.hpp"
#include "ui/ui_renderer.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <windows.h>

#ifndef XROVERLAY_SOURCE_DIR
#error "XROVERLAY_SOURCE_DIR must be defined"
#endif

using Microsoft::WRL::ComPtr;

namespace {

constexpr std::string_view kSvDoc = R"(
state level = 0.25
state on = true
column {
  padding: 10
  gap: 10
  text { id: label; text: "Level {level:%}"; font_size: 12 }
  slider { id: s; value: {level}; min: 0; max: 1; step: 0.25; height: 20; on_change: level_changed }
  toggle { id: t; checked: {on}; on_change: toggled }
  button { id: b; text: "Go"; height: 30; on_click: go }
  slider { id: local; value: 0.5; height: 20 }
}
)";

std::filesystem::path MainLayout()
{
    return std::filesystem::path{XROVERLAY_SOURCE_DIR} / "assets" / "layouts" / "main.xrui";
}

xr::Uv CenterOf(const ui::UiDocument& objDoc, std::string_view svId)
{
    const ui::Widget* pW = objDoc.FindById(svId);
    if (!pW) {
        throw xrtest::Failure{"missing widget " + std::string{svId}, __FILE__, __LINE__};
    }
    return {(pW->rect.x + pW->rect.width * 0.5f) / objDoc.Width(), (pW->rect.y + pW->rect.height * 0.5f) / objDoc.Height()};
}

xr::Uv PointIn(const ui::UiDocument& objDoc, std::string_view svId, float fFx, float fFy)
{
    const ui::Widget* pW = objDoc.FindById(svId);
    if (!pW) {
        throw xrtest::Failure{"missing widget " + std::string{svId}, __FILE__, __LINE__};
    }
    return {(pW->rect.x + pW->rect.width * fFx) / objDoc.Width(), (pW->rect.y + pW->rect.height * fFy) / objDoc.Height()};
}

struct Loaded {
    ui::UiDocument m_objDoc{400.0f, 200.0f};
    std::vector<ui::ActionEvent> m_vecEvents;

    explicit Loaded(std::string_view svSource)
    {
        if (!m_objDoc.Load(svSource)) {
            throw xrtest::Failure{"load failed: " + m_objDoc.LastError()->message, __FILE__, __LINE__};
        }
        m_objDoc.SetActionHandler([this](const ui::ActionEvent& objE) { m_vecEvents.push_back(objE); });
        m_objDoc.UpdateLayout(&ui::EstimateText);
        m_objDoc.MarkRendered();
    }
};

class TempDir final {
public:
    TempDir() : m_objPath(std::filesystem::temp_directory_path() / ("xroverlay-ui-" + std::to_string(GetCurrentProcessId()) + "-" +
                                                                 std::to_string(GetTickCount64())))
    {
        std::filesystem::create_directories(m_objPath);
    }
    ~TempDir()
    {
        std::error_code objEc;
        std::filesystem::remove_all(m_objPath, objEc);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    [[nodiscard]] const std::filesystem::path& Path() const noexcept { return m_objPath; }

private:
    std::filesystem::path m_objPath;
};

void WriteFile(const std::filesystem::path& objPath, std::string_view svText)
{
    std::ofstream objFile(objPath, std::ios::binary | std::ios::trunc);
    objFile.write(svText.data(), static_cast<std::streamsize>(svText.size()));
}

const xrtest::Pixel& PixelAt(const xrtest::Image& objImage, float fX, float fY)
{
    return objImage.At(static_cast<std::uint32_t>(fX), static_cast<std::uint32_t>(fY));
}

const D3DContext& SharedD3D()
{
    static const D3DContext objContext;
    return objContext;
}

xrtest::Image Capture(const D3DContext& objD3d)
{
    return xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture());
}

UiHost::Options QuietHost()
{
    UiHost::Options objOptions;
    objOptions.log = false;
    objOptions.liveClock = false;
    return objOptions;
}

}

XR_TEST(ui, load_seeds_state_and_tracks_references)
{
    Loaded objT{kSvDoc};
    XR_CHECK(objT.m_objDoc.HasContent());
    XR_CHECK(!objT.m_objDoc.LastError());
    XR_CHECK_NEAR(objT.m_objDoc.Number("level", -1.0), 0.25, 0.0);
    XR_CHECK_NEAR(objT.m_objDoc.Number("on", -1.0), 1.0, 0.0);
    XR_CHECK(objT.m_objDoc.IsReferenced("level"));
    XR_CHECK(objT.m_objDoc.IsReferenced("on"));
    XR_CHECK(!objT.m_objDoc.IsReferenced("fps"));
    XR_CHECK(objT.m_objDoc.ResolveText(*objT.m_objDoc.FindById("label")) == "Level 25%");
    XR_CHECK(objT.m_objDoc.WidgetChecked(*objT.m_objDoc.FindById("t")));
}

XR_TEST(ui, dirty_flag_only_set_by_relevant_changes)
{
    Loaded objT{kSvDoc};
    XR_CHECK(!objT.m_objDoc.NeedsRender());
    objT.m_objDoc.SetVariable("fps", 90.0);
    XR_CHECK(!objT.m_objDoc.NeedsRender());
    objT.m_objDoc.SetVariable("level", 0.25);
    XR_CHECK(!objT.m_objDoc.NeedsRender());
    objT.m_objDoc.PointerMove({0.99f, 0.99f});
    XR_CHECK(!objT.m_objDoc.NeedsRender());
    objT.m_objDoc.SetVariable("level", 0.5);
    XR_CHECK(objT.m_objDoc.NeedsRender());
    XR_CHECK(objT.m_objDoc.NeedsLayout());
    objT.m_objDoc.UpdateLayout(&ui::EstimateText);
    XR_CHECK(!objT.m_objDoc.NeedsLayout());
    objT.m_objDoc.MarkRendered();
    XR_CHECK(!objT.m_objDoc.NeedsRender());
}

XR_TEST(ui, paint_only_bindings_do_not_repeat_layout)
{
    Loaded objT{R"(
        column {
            opacity: {opacity}
            slider { value: {level} }
            toggle { checked: {enabled} }
            progress { value: {progress} }
            text { text: "{caption}"; opacity: {caption} }
        }
    )"};
    for (const std::string_view svName : {"opacity", "level", "enabled", "progress"}) {
        objT.m_objDoc.SetVariable(svName, 0.5);
        XR_CHECK(objT.m_objDoc.NeedsRender());
        XR_CHECK(!objT.m_objDoc.NeedsLayout());
        objT.m_objDoc.MarkRendered();
    }
    objT.m_objDoc.SetVariable("caption", std::string{"New text"});
    XR_CHECK(objT.m_objDoc.NeedsRender());
    XR_CHECK(objT.m_objDoc.NeedsLayout());
    objT.m_objDoc.SetVariable("opacity", 0.75);
    XR_CHECK(objT.m_objDoc.NeedsLayout());
}

XR_TEST(ui, button_click_fires_callback_only_when_released_inside)
{
    Loaded objT{kSvDoc};
    const xr::Uv uvButton = CenterOf(objT.m_objDoc, "b");

    objT.m_objDoc.PointerMove(uvButton);
    XR_CHECK(objT.m_objDoc.IsHovered(*objT.m_objDoc.FindById("b")));
    XR_CHECK(objT.m_objDoc.NeedsRender());
    objT.m_objDoc.MarkRendered();

    objT.m_objDoc.PointerDown(uvButton);
    XR_CHECK(objT.m_objDoc.IsPressed(*objT.m_objDoc.FindById("b")));
    objT.m_objDoc.PointerUp(uvButton);
    XR_CHECK(objT.m_vecEvents.size() == 1);
    XR_CHECK(objT.m_vecEvents[0].action == "go" && objT.m_vecEvents[0].widgetId == "b");
    XR_CHECK_NEAR(objT.m_vecEvents[0].value, 1.0, 0.0);

    objT.m_objDoc.PointerDown(uvButton);
    objT.m_objDoc.PointerMove({0.99f, 0.01f});
    objT.m_objDoc.PointerUp({0.99f, 0.01f});
    XR_CHECK(objT.m_vecEvents.size() == 1);

    objT.m_objDoc.PointerMove(uvButton);
    objT.m_objDoc.PointerDown(uvButton);
    objT.m_objDoc.PointerLeave();
    XR_CHECK(!objT.m_objDoc.IsPressed(*objT.m_objDoc.FindById("b")));
    XR_CHECK(!objT.m_objDoc.IsHovered(*objT.m_objDoc.FindById("b")));
    objT.m_objDoc.PointerUp(uvButton);
    XR_CHECK(objT.m_vecEvents.size() == 1);
}

XR_TEST(ui, slider_drag_updates_binding_with_step_and_callbacks)
{
    Loaded objT{kSvDoc};
    const ui::Widget& objSlider = *objT.m_objDoc.FindById("s");
    const ui::SliderGeometry objG = ui::SliderGeometryFor(objSlider);
    const auto fnAt = [&](float fFraction) { return xr::Uv{(objG.left + (objG.right - objG.left) * fFraction) / 400.0f, objG.centerY / 200.0f}; };

    objT.m_objDoc.PointerDown(fnAt(0.0f));
    XR_CHECK_NEAR(objT.m_objDoc.Number("level", -1.0), 0.0, 1e-9);
    XR_CHECK(objT.m_vecEvents.size() == 1 && objT.m_vecEvents[0].action == "level_changed");

    objT.m_objDoc.PointerMove(fnAt(0.70f));
    XR_CHECK_NEAR(objT.m_objDoc.Number("level", -1.0), 0.75, 1e-9);
    XR_CHECK(objT.m_objDoc.ResolveText(*objT.m_objDoc.FindById("label")) == "Level 75%");
    objT.m_objDoc.PointerMove(fnAt(0.74f));
    XR_CHECK(objT.m_vecEvents.size() == 2);

    objT.m_objDoc.PointerMove({1.5f, -0.5f});
    XR_CHECK_NEAR(objT.m_objDoc.Number("level", -1.0), 1.0, 1e-9);
    XR_CHECK_NEAR(objT.m_vecEvents.back().value, 1.0, 1e-9);
    objT.m_objDoc.PointerUp({1.5f, -0.5f});
    const std::size_t nAfterUp = objT.m_vecEvents.size();
    objT.m_objDoc.PointerMove(fnAt(0.0f));
    XR_CHECK(objT.m_vecEvents.size() == nAfterUp);
    XR_CHECK_NEAR(objT.m_objDoc.WidgetFraction(objSlider), 1.0, 1e-9);
}

XR_TEST(ui, toggle_click_flips_bound_state)
{
    Loaded objT{kSvDoc};
    const xr::Uv uvToggle = PointIn(objT.m_objDoc, "t", 0.05f, 0.5f);
    objT.m_objDoc.PointerDown(uvToggle);
    objT.m_objDoc.PointerUp(uvToggle);
    XR_CHECK_NEAR(objT.m_objDoc.Number("on", -1.0), 0.0, 0.0);
    XR_CHECK(objT.m_vecEvents.size() == 1 && objT.m_vecEvents[0].action == "toggled");
    XR_CHECK_NEAR(objT.m_vecEvents[0].value, 0.0, 0.0);
    objT.m_objDoc.PointerDown(uvToggle);
    objT.m_objDoc.PointerUp(uvToggle);
    XR_CHECK(objT.m_objDoc.WidgetChecked(*objT.m_objDoc.FindById("t")));
}

XR_TEST(ui, invalid_reload_keeps_last_valid_tree)
{
    Loaded objT{kSvDoc};
    const ui::Widget* pBefore = objT.m_objDoc.Root();
    objT.m_objDoc.SetVariable("level", 0.75);

    XR_CHECK(!objT.m_objDoc.Load("column {\n  text { text: \"broken\" \n"));
    XR_CHECK(objT.m_objDoc.LastError().has_value());
    XR_CHECK(objT.m_objDoc.LastError()->line == 3);
    XR_CHECK(objT.m_objDoc.Root() == pBefore);
    XR_CHECK(objT.m_objDoc.FindById("b") != nullptr);

    XR_CHECK(!objT.m_objDoc.Load("column { button { on_change: x } }"));
    XR_CHECK(objT.m_objDoc.LastError()->line == 1 && objT.m_objDoc.LastError()->column == 19);
    XR_CHECK(objT.m_objDoc.FindById("b") != nullptr);

    XR_CHECK(objT.m_objDoc.Load("state level = 0.1\ncolumn { text { id: fresh; text: \"{level}\" } }"));
    XR_CHECK(!objT.m_objDoc.LastError());
    XR_CHECK(objT.m_objDoc.FindById("fresh") != nullptr);
    XR_CHECK(objT.m_objDoc.FindById("b") == nullptr);
    XR_CHECK_NEAR(objT.m_objDoc.Number("level", -1.0), 0.75, 0.0);
    XR_CHECK(objT.m_objDoc.NeedsRender());
}

XR_TEST(ui, local_widget_values_survive_hot_reload_by_id)
{
    Loaded objT{kSvDoc};
    const ui::Widget& objLocal = *objT.m_objDoc.FindById("local");
    const ui::SliderGeometry objG = ui::SliderGeometryFor(objLocal);
    const xr::Uv uvNearEnd{(objG.left + (objG.right - objG.left) * 0.9f) / 400.0f, objG.centerY / 200.0f};
    objT.m_objDoc.PointerDown(uvNearEnd);
    objT.m_objDoc.PointerUp(uvNearEnd);
    const double dDragged = objT.m_objDoc.WidgetValue(*objT.m_objDoc.FindById("local"));
    XR_CHECK(dDragged > 0.85);
    XR_CHECK(objT.m_objDoc.Load(kSvDoc));
    XR_CHECK_NEAR(objT.m_objDoc.WidgetValue(*objT.m_objDoc.FindById("local")), dDragged, 1e-9);
}

XR_TEST(ui, missing_file_reports_error_without_position)
{
    ui::UiDocument objDoc{100.0f, 100.0f};
    XR_CHECK(!objDoc.LoadFile(std::filesystem::path{XROVERLAY_SOURCE_DIR} / "assets" / "does-not-exist.xrui"));
    XR_CHECK(objDoc.LastError()->line == 0);
    XR_CHECK(!objDoc.HasContent());
}

XR_TEST(uirender, main_layout_renders_dashboard_pixels)
{
    const D3DContext& objD3d = SharedD3D();
    UiRenderer objRenderer(objD3d);
    ui::UiDocument objDoc{static_cast<float>(D3DContext::Width), static_cast<float>(D3DContext::Height)};
    XR_CHECK(objDoc.LoadFile(MainLayout()));
    objDoc.SetVariable("mode", std::string{"Test"});
    objDoc.SetVariable("time", std::string{"12:34"});
    objDoc.SetVariable("fps", 90.0);
    objDoc.SetVariable("last_action", std::string{"none"});
    objDoc.UpdateLayout(objRenderer.Measurer());
    objRenderer.Render(objDoc);
    objDoc.MarkRendered();

    const xrtest::Image objImage = Capture(objD3d);
    xrtest::WritePng(std::filesystem::path{XROVERLAY_PREVIEW_PNG}.replace_filename("test_ui_main.png"), objImage);

    XR_CHECK(objImage.At(0, 0).m_uA == 0);
    XR_CHECK(objImage.At(objImage.m_uWidth - 1, objImage.m_uHeight - 1).m_uA == 0);
    XR_CHECK(objImage.At(3, 3).m_uA == 0);

    const xrtest::Pixel& objSurface = objImage.At(8, 128);
    XR_CHECK(objSurface.m_uA > 170 && objSurface.m_uA < 240);
    XR_CHECK(objSurface.m_uR < 30 && objSurface.m_uB < 40);

    XR_CHECK(objDoc.FindById("media")->rect.width == 0.0f);
    XR_CHECK(objDoc.FindById("opacity")->rect.width == 0.0f);
    for (const char* pchId : {"header", "tabs", "home", "windows", "win_dashboard", "win_keyboard", "show_desktop", "free_keyboard", "actions", "recenter", "reload", "quit", "clock"}) {
        const ui::Widget* pW = objDoc.FindById(pchId);
        XR_CHECK(pW != nullptr);
        XR_CHECK(pW->rect.width > 0.0f && pW->rect.height > 0.0f);
        XR_CHECK(pW->rect.x >= 0.0f && pW->rect.y >= 0.0f);
        XR_CHECK(pW->rect.x + pW->rect.width <= 512.5f && pW->rect.y + pW->rect.height <= 256.5f);
    }

    const ui::Widget& objRecenter = *objDoc.FindById("recenter");
    const xrtest::Pixel& objBlue = PixelAt(objImage, objRecenter.rect.x + 5.0f, objRecenter.rect.y + objRecenter.rect.height * 0.5f);
    XR_CHECK(objBlue.m_uB > objBlue.m_uR + 60);

    const ui::Widget& objQuit = *objDoc.FindById("quit");
    const xrtest::Pixel& objQuitFill = PixelAt(objImage, objQuit.rect.x + 5.0f, objQuit.rect.y + objQuit.rect.height * 0.5f);
    const xrtest::Pixel& objPanelFill = PixelAt(objImage, 6.0f, objQuit.rect.y + objQuit.rect.height * 0.5f);
    XR_CHECK(objQuitFill.m_uR > objPanelFill.m_uR + 5);

    XR_CHECK(objDoc.FindById("show_dashboard") == nullptr);
    XR_CHECK(objDoc.Number("vis_desktop", -1.0) == 1.0 && objDoc.Number("vis_keyboard", -1.0) == 0.0);

    const ui::Widget& objClock = *objDoc.FindById("clock");
    int iWhite = 0;
    for (float fY = objClock.rect.y; fY < objClock.rect.y + objClock.rect.height; fY += 1.0f) {
        for (float fX = objClock.rect.x; fX < objClock.rect.x + objClock.rect.width; fX += 1.0f) {
            const xrtest::Pixel& objP = PixelAt(objImage, fX, fY);
            iWhite += (objP.m_uR > 180 && objP.m_uG > 180 && objP.m_uB > 180) ? 1 : 0;
        }
    }
    XR_CHECK(iWhite > 30);

    for (const xrtest::Pixel& objP : objImage.m_vecPixels) {
        XR_CHECK(objP.m_uR <= objP.m_uA && objP.m_uG <= objP.m_uA && objP.m_uB <= objP.m_uA);
    }
}

XR_TEST(uirender, hover_and_opacity_changes_rerender_pixels)
{
    const D3DContext& objD3d = SharedD3D();
    UiRenderer objRenderer(objD3d);
    ui::UiDocument objDoc{static_cast<float>(D3DContext::Width), static_cast<float>(D3DContext::Height)};
    XR_CHECK(objDoc.LoadFile(MainLayout()));
    objDoc.UpdateLayout(objRenderer.Measurer());
    objRenderer.Render(objDoc);
    objDoc.MarkRendered();
    const xrtest::Image objBefore = Capture(objD3d);

    const ui::Widget& objReload = *objDoc.FindById("reload");
    const float fPx = objReload.rect.x + 5.0f;
    const float fPy = objReload.rect.y + objReload.rect.height * 0.5f;
    objDoc.PointerMove({fPx / objDoc.Width(), fPy / objDoc.Height()});
    XR_CHECK(objDoc.NeedsRender());
    objDoc.UpdateLayout(objRenderer.Measurer());
    objRenderer.Render(objDoc);
    objDoc.MarkRendered();
    const xrtest::Image objHovered = Capture(objD3d);
    XR_CHECK(PixelAt(objHovered, fPx, fPy).m_uR > PixelAt(objBefore, fPx, fPy).m_uR + 10);

    objDoc.SetVariable("tab", 4.0);
    XR_CHECK(objDoc.NeedsLayout());
    objDoc.UpdateLayout(objRenderer.Measurer());
    XR_CHECK(objDoc.FindById("opacity")->rect.width > 0.0f);
    XR_CHECK(objDoc.FindById("reload")->rect.width == 0.0f);
    const ui::Widget& objSlider = *objDoc.FindById("opacity");
    const ui::SliderGeometry objG = ui::SliderGeometryFor(objSlider);
    objDoc.PointerDown({objG.left / objDoc.Width(), objG.centerY / objDoc.Height()});
    objDoc.PointerUp({objG.left / objDoc.Width(), objG.centerY / objDoc.Height()});
    XR_CHECK_NEAR(objDoc.Number("opacity", -1.0), 0.35, 1e-9);
    XR_CHECK(objDoc.NeedsRender());
    objDoc.UpdateLayout(objRenderer.Measurer());
    objRenderer.Render(objDoc);
    objDoc.MarkRendered();
    const xrtest::Image objFaded = Capture(objD3d);
    const std::uint8_t uFull = objBefore.At(8, 128).m_uA;
    const std::uint8_t uDim = objFaded.At(8, 128).m_uA;
    XR_CHECK(uDim < uFull / 2);
    XR_CHECK(uDim > 20);
    XR_CHECK(objRenderer.RenderCount() == 3);
}

XR_TEST(host, file_watcher_detects_writes_and_recreation)
{
    TempDir objDir;
    const std::filesystem::path objFile = objDir.Path() / "watched.xrui";
    WriteFile(objFile, "row {}");
    FileWatcher objWatcher(objFile);
    XR_CHECK(objWatcher.WaitHandle() != nullptr);
    XR_CHECK(!objWatcher.Poll());
    WriteFile(objFile, "column {}");
    XR_CHECK(objWatcher.Poll());
    XR_CHECK(!objWatcher.Poll());
    std::filesystem::remove(objFile);
    XR_CHECK(!objWatcher.Poll());
    WriteFile(objFile, "stack {}");
    XR_CHECK(objWatcher.Poll());
}

XR_TEST(host, hot_reload_renders_once_per_change_and_keeps_last_valid)
{
    TempDir objDir;
    const std::filesystem::path objFile = objDir.Path() / "main.xrui";
    WriteFile(objFile, R"(column { padding: 8; bg: #202020; button { id: first; text: "One"; on_click: one } })");

    const D3DContext& objD3d = SharedD3D();
    UiHost objHost(objD3d, objFile, QuietHost());
    XR_CHECK(objHost.Document().HasContent());
    XR_CHECK(objHost.Tick());
    XR_CHECK(!objHost.Tick());
    XR_CHECK(!objHost.Tick());
    XR_CHECK(objHost.Renderer().RenderCount() == 1);

    objHost.Document().SetVariable("fps", 120.0);
    XR_CHECK(!objHost.Tick());

    WriteFile(objFile, R"(column { padding: 8; bg: #202020; button { id: second; text: "Two, longer"; on_click: two } })");
    XR_CHECK(objHost.Tick());
    XR_CHECK(objHost.Document().FindById("second") != nullptr);
    XR_CHECK(objHost.ReloadCount() == 2);

    WriteFile(objFile, "column { button { id: third; text: \"x\" }\n");
    XR_CHECK(!objHost.Tick());
    XR_CHECK(objHost.Document().LastError().has_value());
    XR_CHECK(objHost.Document().LastError()->line == 2);
    XR_CHECK(objHost.Document().FindById("second") != nullptr);
    XR_CHECK(objHost.Renderer().RenderCount() == 2);

    WriteFile(objFile, R"(column { bg: #303030; text { id: third; text: "fixed {fps}" } })");
    XR_CHECK(objHost.Tick());
    XR_CHECK(objHost.Document().FindById("third") != nullptr);
    XR_CHECK(!objHost.Document().LastError());
    objHost.Document().SetVariable("fps", 121.0);
    XR_CHECK(objHost.Tick());
    XR_CHECK(objHost.Renderer().RenderCount() == 4);

    const xrtest::Image objImage = Capture(objD3d);
    XR_CHECK(objImage.At(256, 128).m_uA > 0);
}

XR_TEST(host, truncated_file_during_save_is_ignored)
{
    TempDir objDir;
    const std::filesystem::path objFile = objDir.Path() / "saving.xrui";
    WriteFile(objFile, R"(column { bg: #101010; text { id: a; text: "A" } })");
    UiHost objHost(SharedD3D(), objFile, QuietHost());
    XR_CHECK(objHost.Tick());

    WriteFile(objFile, "");
    XR_CHECK(!objHost.Tick());
    XR_CHECK(!objHost.Document().LastError());
    XR_CHECK(objHost.Document().FindById("a") != nullptr);

    WriteFile(objFile, R"(column { bg: #101010; text { id: b; text: "B, saved" } })");
    XR_CHECK(objHost.Tick());
    XR_CHECK(objHost.Document().FindById("b") != nullptr);
    XR_CHECK(!objHost.Document().LastError());
}

XR_TEST(host, builtin_actions_quit_and_reload)
{
    TempDir objDir;
    const std::filesystem::path objFile = objDir.Path() / "actions.xrui";
    WriteFile(objFile, R"(row { gap: 4; button { id: r; text: "Reload"; width: fill; on_click: reload } button { id: q; text: "Quit"; width: fill; on_click: quit } })");

    UiHost objHost(SharedD3D(), objFile, QuietHost());
    std::vector<std::string> vecSeen;
    objHost.SetActionHandler([&](const ui::ActionEvent& objE) { vecSeen.push_back(objE.action); });
    XR_CHECK(objHost.Tick());

    const xr::Uv uvReload = CenterOf(objHost.Document(), "r");
    objHost.PointerMove(uvReload);
    objHost.PointerDown(uvReload);
    objHost.PointerUp(uvReload);
    XR_CHECK(vecSeen.size() == 1 && vecSeen[0] == "reload");
    XR_CHECK(objHost.Tick());
    XR_CHECK(objHost.ReloadCount() == 2);

    const xr::Uv uvQuit = CenterOf(objHost.Document(), "q");
    objHost.PointerDown(uvQuit);
    objHost.PointerUp(uvQuit);
    XR_CHECK(objHost.QuitRequested());
    const ui::VarValue* pLast = objHost.Document().Variable("last_action");
    XR_CHECK(pLast && std::get<std::string>(*pLast) == "quit");
}

XR_TEST(host, invalid_initial_layout_keeps_placeholder_texture)
{
    TempDir objDir;
    const std::filesystem::path objFile = objDir.Path() / "bad.xrui";
    WriteFile(objFile, "column { oops }");
    const D3DContext objD3d;
    const xrtest::Image objPlaceholder = Capture(objD3d);
    UiHost objHost(objD3d, objFile, QuietHost());
    XR_CHECK(!objHost.Document().HasContent());
    XR_CHECK(objHost.Document().LastError().has_value());
    XR_CHECK(!objHost.Tick());
    const xrtest::Image objAfter = Capture(objD3d);
    XR_CHECK(objAfter.m_vecPixels.size() == objPlaceholder.m_vecPixels.size());
    XR_CHECK(objAfter.At(256, 128).m_uR == objPlaceholder.At(256, 128).m_uR);
    XR_CHECK(objAfter.At(100, 128).m_uA == objPlaceholder.At(100, 128).m_uA);

    WriteFile(objFile, "column { bg: #00FF00 }");
    XR_CHECK(objHost.Tick());
    XR_CHECK(Capture(objD3d).At(256, 128).m_uG > 200);
}

XR_TEST(host, preview_window_mouse_clicks_reach_xrui_buttons)
{
    const D3DContext& objD3d = SharedD3D();
    UiHost objHost(objD3d, MainLayout(), QuietHost());
    std::vector<ui::ActionEvent> vecSeen;
    objHost.SetActionHandler([&](const ui::ActionEvent& objE) { vecSeen.push_back(objE); });
    XR_CHECK(objHost.Tick());

    PreviewWindow::Options objOptions;
    objOptions.clientWidth = 1024;
    objOptions.clientHeight = 600;
    objOptions.visible = false;
    PreviewWindow objWindow(objD3d, objHost, objOptions);
    const xr::Rect rcRect = objWindow.OverlayRect();

    const auto fnClient = [&](xr::Uv uvUv) {
        return MAKELPARAM(static_cast<int>(rcRect.x + uvUv.u * rcRect.width), static_cast<int>(rcRect.y + uvUv.v * rcRect.height));
    };
    const LPARAM lpRecenter = fnClient(CenterOf(objHost.Document(), "recenter"));
    SendMessageW(objWindow.Handle(), WM_MOUSEMOVE, 0, lpRecenter);
    XR_CHECK(objHost.Document().IsHovered(*objHost.Document().FindById("recenter")));
    XR_CHECK(objHost.Tick());
    SendMessageW(objWindow.Handle(), WM_LBUTTONDOWN, MK_LBUTTON, lpRecenter);
    SendMessageW(objWindow.Handle(), WM_LBUTTONUP, 0, lpRecenter);
    XR_CHECK(vecSeen.size() == 1);
    XR_CHECK(vecSeen[0].action == "recenter" && vecSeen[0].widgetId == "recenter");
    XR_CHECK(objHost.Tick());

    const ui::Widget& objTabs = *objHost.Document().FindById("tabs");
    XR_CHECK(objTabs.parts.size() == 5);
    const xr::Rect& rcSettingsTab = objTabs.parts[4];
    const LPARAM lpTabPoint = fnClient({(rcSettingsTab.x + rcSettingsTab.width * 0.5f) / objHost.Document().Width(),
                                    (rcSettingsTab.y + rcSettingsTab.height * 0.5f) / objHost.Document().Height()});
    SendMessageW(objWindow.Handle(), WM_MOUSEMOVE, 0, lpTabPoint);
    SendMessageW(objWindow.Handle(), WM_LBUTTONDOWN, MK_LBUTTON, lpTabPoint);
    SendMessageW(objWindow.Handle(), WM_LBUTTONUP, 0, lpTabPoint);
    XR_CHECK(vecSeen.size() == 2 && vecSeen[1].action == "tab_changed");
    XR_CHECK_NEAR(vecSeen[1].value, 4.0, 0.0);
    XR_CHECK_NEAR(objHost.Document().Number("tab", -1.0), 4.0, 0.0);
    XR_CHECK(objHost.Tick());

    const LPARAM lpHaptics = fnClient(PointIn(objHost.Document(), "haptics", 0.1f, 0.5f));
    SendMessageW(objWindow.Handle(), WM_LBUTTONDOWN, MK_LBUTTON, lpHaptics);
    SendMessageW(objWindow.Handle(), WM_LBUTTONUP, 0, lpHaptics);
    XR_CHECK(vecSeen.size() == 3 && vecSeen[2].action == "haptics_changed");
    XR_CHECK_NEAR(objHost.Document().Number("haptics", -1.0), 0.0, 0.0);

    objWindow.Draw();
    ComPtr<ID3D11Texture2D> pBackBuffer;
    XR_CHECK(SUCCEEDED(objWindow.SwapChain()->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer))));
    const xrtest::Image objComposite = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), pBackBuffer.Get());
    xrtest::WritePng(std::filesystem::path{XROVERLAY_PREVIEW_PNG}.replace_filename("test_ui_preview_window.png"), objComposite);
    XR_CHECK(objComposite.At(4, 4).m_uA == 255);
}
