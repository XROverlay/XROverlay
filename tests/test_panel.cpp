#include "test_framework.hpp"
#include "test_support.hpp"

#include "core/core_d3d_context.hpp"
#include "core/core_laser_pointer.hpp"
#include "core/core_overlay_math.hpp"
#include "core/core_render_target.hpp"
#include "desktop/desktop_capture.hpp"
#include "desktop/desktop_input.hpp"
#include "panels/panels_config.hpp"
#include "ui/ui_localization.hpp"
#include "ui/ui_document.hpp"
#include "ui/ui_host.hpp"
#include "ui/ui_renderer.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include <windows.h>

#ifndef XROVERLAY_SOURCE_DIR
#error "XROVERLAY_SOURCE_DIR must be defined"
#endif

namespace {

const std::filesystem::path kObjAssets = std::filesystem::path{XROVERLAY_SOURCE_DIR} / "assets";

constexpr std::string_view kSvTabsDoc = R"(
state page = 0
column {
  padding: 8
  tabs {
    id: t
    value: {page}
    height: fill
    on_change: switched
    page { id: p0; title: "One"; button { id: b0; text: "Zero"; height: 40; on_click: zero; on_right_click: ctx; on_middle_click: mid; on_long_press: hold } }
    page { id: p1; title: "Two"; button { id: b1; text: "First"; height: 40; on_click: first } }
    page { id: p2; title: "@three"; text { id: label; text: "@greeting" } }
  }
}
)";

struct Doc {
    ui::UiDocument m_objDoc{400.0f, 200.0f};
    std::vector<ui::ActionEvent> m_vecEvents;

    explicit Doc(std::string_view svSource)
    {
        if (!m_objDoc.Load(svSource)) {
            throw xrtest::Failure{"load failed: " + m_objDoc.LastError()->message, __FILE__, __LINE__};
        }
        m_objDoc.SetActionHandler([this](const ui::ActionEvent& objE) { m_vecEvents.push_back(objE); });
        Layout();
    }

    void Layout()
    {
        m_objDoc.UpdateLayout(&ui::EstimateText);
        m_objDoc.MarkRendered();
    }

    xr::Uv Center(std::string_view svId) const
    {
        const ui::Widget& objW = *m_objDoc.FindById(svId);
        return {(objW.rect.x + objW.rect.width * 0.5f) / m_objDoc.Width(), (objW.rect.y + objW.rect.height * 0.5f) / m_objDoc.Height()};
    }

    xr::Uv Tab(std::size_t nIndex) const
    {
        const xr::Rect& rcR = m_objDoc.FindById("t")->parts.at(nIndex);
        return {(rcR.x + rcR.width * 0.5f) / m_objDoc.Width(), (rcR.y + rcR.height * 0.5f) / m_objDoc.Height()};
    }

    void Click(xr::Uv uvUv)
    {
        m_objDoc.PointerMove(uvUv);
        m_objDoc.PointerDown(uvUv);
        m_objDoc.PointerUp(uvUv);
    }
};

std::string ReadText(const std::filesystem::path& objPath)
{
    std::ifstream objFile(objPath, std::ios::binary);
    return {std::istreambuf_iterator<char>(objFile), std::istreambuf_iterator<char>()};
}

struct Recorder final : xr::PointerSink {
    std::vector<std::string> m_vecLog;
    std::string m_strName;
    explicit Recorder(std::string strN) : m_strName(std::move(strN)) {}
    void PointerMove(xr::Uv) override { m_vecLog.push_back(m_strName + ":move"); }
    void PointerDown(xr::Uv) override { m_vecLog.push_back(m_strName + ":down"); }
    void PointerUp(xr::Uv) override { m_vecLog.push_back(m_strName + ":up"); }
    void PointerLeave() override { m_vecLog.push_back(m_strName + ":leave"); }
    void PointerAltClick(xr::Uv, xr::AltButton eB) override { m_vecLog.push_back(m_strName + (eB == xr::AltButton::Right ? ":right" : ":middle")); }
    void PointerLongPress(xr::Uv) override { m_vecLog.push_back(m_strName + ":long"); }
};

xr::LaserFrame Aim(int iTarget, float fU, bool bTrigger, double dTime)
{
    xr::LaserFrame objFrame;
    objFrame.time = dTime;
    objFrame[xr::Hand::Right] = {true, true, {fU, 0.5f}, bTrigger, iTarget, false, false};
    return objFrame;
}

class TempDir final {
public:
    TempDir() : m_objPath(std::filesystem::temp_directory_path() / ("xroverlay-panels-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64())))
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

}

XR_TEST(tabs, only_selected_page_is_laid_out)
{
    Doc objT{kSvTabsDoc};
    const ui::Widget& objTabs = *objT.m_objDoc.FindById("t");
    XR_CHECK(objTabs.parts.size() == 3);
    XR_CHECK(objTabs.parts[0].x < objTabs.parts[1].x && objTabs.parts[1].x < objTabs.parts[2].x);
    XR_CHECK(objT.m_objDoc.FindById("p0")->rect.width > 0.0f);
    XR_CHECK(objT.m_objDoc.FindById("p1")->rect.width == 0.0f);
    XR_CHECK(objT.m_objDoc.FindById("b1")->rect.width == 0.0f);
    XR_CHECK(objT.m_objDoc.FindById("p0")->rect.y >= objTabs.parts[0].y + objTabs.parts[0].height);
    XR_CHECK(objT.m_objDoc.SelectedTab(objTabs) == 0);
}

XR_TEST(tabs, clicking_tab_switches_page_and_fires_change)
{
    Doc objT{kSvTabsDoc};
    objT.m_objDoc.PointerMove(objT.Tab(1));
    XR_CHECK(objT.m_objDoc.HoveredTab(*objT.m_objDoc.FindById("t")) == 1);
    objT.Click(objT.Tab(1));
    XR_CHECK(objT.m_vecEvents.size() == 1 && objT.m_vecEvents[0].action == "switched");
    XR_CHECK_NEAR(objT.m_vecEvents[0].value, 1.0, 0.0);
    XR_CHECK_NEAR(objT.m_objDoc.Number("page", -1.0), 1.0, 0.0);
    XR_CHECK(objT.m_objDoc.NeedsLayout());
    objT.Layout();
    XR_CHECK(objT.m_objDoc.FindById("b1")->rect.width > 0.0f);
    XR_CHECK(objT.m_objDoc.FindById("b0")->rect.width == 0.0f);

    objT.Click(objT.Center("b1"));
    XR_CHECK(objT.m_vecEvents.size() == 2 && objT.m_vecEvents[1].action == "first");

    objT.Click(objT.Tab(1));
    XR_CHECK(objT.m_vecEvents.size() == 2);

    objT.m_objDoc.PointerDown(objT.Tab(0));
    objT.m_objDoc.PointerMove(objT.Tab(2));
    objT.m_objDoc.PointerUp(objT.Tab(2));
    XR_CHECK(objT.m_vecEvents.size() == 2);

    objT.m_objDoc.SetVariable("page", 2.0);
    objT.Layout();
    XR_CHECK(objT.m_objDoc.FindById("label")->rect.width > 0.0f);
    objT.m_objDoc.SetVariable("page", 9.0);
    XR_CHECK(objT.m_objDoc.SelectedTab(*objT.m_objDoc.FindById("t")) == 2);
}

XR_TEST(tabs, schema_errors_are_positioned)
{
    ui::UiDocument objDoc{100.0f, 100.0f};
    XR_CHECK(!objDoc.Load("column {\n  page { title: \"x\" }\n}"));
    XR_CHECK(objDoc.LastError()->line == 2 && objDoc.LastError()->message.find("inside 'tabs'") != std::string::npos);
    XR_CHECK(!objDoc.Load("tabs {\n  page {}\n  row {}\n}"));
    XR_CHECK(objDoc.LastError()->line == 3 && objDoc.LastError()->message.find("only contain 'page'") != std::string::npos);
    XR_CHECK(!objDoc.Load("tabs {}"));
    XR_CHECK(objDoc.LastError()->message.find("at least one 'page'") != std::string::npos);
    XR_CHECK(!objDoc.Load("column { title: \"x\" }"));
    XR_CHECK(!objDoc.Load("column { text { on_long_press: x } }"));
    XR_CHECK(objDoc.Load("tabs { page { title: \"only\" } }"));
}

XR_TEST(tabs, right_middle_and_long_press_events)
{
    Doc objT{kSvTabsDoc};
    const xr::Uv uvB0 = objT.Center("b0");
    objT.m_objDoc.PointerAltClick(uvB0, xr::AltButton::Right);
    objT.m_objDoc.PointerAltClick(uvB0, xr::AltButton::Middle);
    XR_CHECK(objT.m_vecEvents.size() == 2 && objT.m_vecEvents[0].action == "ctx" && objT.m_vecEvents[1].action == "mid");

    objT.m_objDoc.PointerDown(uvB0);
    objT.m_objDoc.PointerLongPress(uvB0);
    XR_CHECK(objT.m_vecEvents.size() == 3 && objT.m_vecEvents[2].action == "hold");
    XR_CHECK(!objT.m_objDoc.IsPressed(*objT.m_objDoc.FindById("b0")));
    objT.m_objDoc.PointerUp(uvB0);
    XR_CHECK(objT.m_vecEvents.size() == 3);

    objT.m_objDoc.PointerLongPress(uvB0);
    XR_CHECK(objT.m_vecEvents.size() == 3);
}

XR_TEST(tabs, tabs_render_selected_tab_in_accent)
{
    const D3DContext objD3d;
    UiRenderer objRenderer(objD3d);
    ui::UiDocument objDoc{static_cast<float>(D3DContext::Width), static_cast<float>(D3DContext::Height)};
    XR_CHECK(objDoc.Load(kSvTabsDoc));
    objDoc.UpdateLayout(objRenderer.Measurer());
    objRenderer.Render(objDoc);
    const xrtest::Image objImage = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture());
    const ui::Widget& objTabs = *objDoc.FindById("t");
    const auto fnAt = [&](const xr::Rect& rcR) {
        return objImage.At(static_cast<std::uint32_t>(rcR.x + 4.0f), static_cast<std::uint32_t>(rcR.y + rcR.height * 0.5f));
    };
    const xrtest::Pixel objSelected = fnAt(objTabs.parts[0]);
    const xrtest::Pixel objOther = fnAt(objTabs.parts[1]);
    XR_CHECK(objSelected.m_uB > objSelected.m_uR + 80);
    XR_CHECK(objOther.m_uB < 90);
}

XR_TEST(i18n, locale_candidates_fall_back_to_english)
{
    XR_CHECK((ui::LocaleCandidates("de-DE") == std::vector<std::string>{"en", "de", "de-DE"}));
    XR_CHECK((ui::LocaleCandidates("en-US") == std::vector<std::string>{"en", "en-US"}));
    XR_CHECK((ui::LocaleCandidates("fr") == std::vector<std::string>{"en", "fr"}));
    XR_CHECK((ui::LocaleCandidates("pt_BR") == std::vector<std::string>{"en", "pt", "pt-BR"}));
    XR_CHECK(!ui::SystemLocale().empty());
}

XR_TEST(i18n, translations_merge_and_resolve_with_bindings)
{
    std::vector<std::string> vecLoaded;
    const ui::TranslationTable objDe = ui::LoadTranslations(kObjAssets / "lang", "de-AT", &vecLoaded);
    XR_CHECK((vecLoaded == std::vector<std::string>{"en", "de"}));
    XR_CHECK(objDe.at("action.quit") == "Beenden");

    std::string strError;
    XR_CHECK(ui::ParseTranslations("[1]", &strError).empty() && !strError.empty());

    Doc objT{kSvTabsDoc};
    objT.m_objDoc.SetVariable("page", 2.0);
    objT.m_objDoc.SetTranslations({{"three", "Drei"}, {"greeting", "Hallo {who}"}});
    XR_CHECK(objT.m_objDoc.IsReferenced("who"));
    objT.Layout();
    objT.m_objDoc.SetVariable("who", std::string{"Welt"});
    XR_CHECK(objT.m_objDoc.NeedsRender());
    XR_CHECK(objT.m_objDoc.ResolveText(*objT.m_objDoc.FindById("label")) == "Hallo Welt");
    XR_CHECK(objT.m_objDoc.ResolveText(objT.m_objDoc.FindById("t")->children[2]) == "Drei");
    XR_CHECK(objT.m_objDoc.Translate("@missing.key") == "missing.key");
    XR_CHECK(objT.m_objDoc.Translate("@@handle") == "@handle");
    XR_CHECK(objT.m_objDoc.Translate("plain") == "plain");
}

XR_TEST(i18n, shipped_language_files_cover_every_english_key)
{
    const ui::TranslationTable objEn = ui::ParseTranslations(ReadText(kObjAssets / "lang" / "en.json"));
    XR_CHECK(objEn.size() > 10);
    for (const char* pchLang : {"de", "es"}) {
        const ui::TranslationTable objOther = ui::ParseTranslations(ReadText(kObjAssets / "lang" / (std::string{pchLang} + ".json")));
        for (const auto& [objKey, objValue] : objEn) {
            XR_CHECK(objOther.contains(objKey));
        }
    }
    const std::string strLayout = ReadText(kObjAssets / "layouts" / "main.xrui");
    for (std::size_t nPos = strLayout.find("\"@"); nPos != std::string::npos; nPos = strLayout.find("\"@", nPos + 1)) {
        const std::string strKey = strLayout.substr(nPos + 2, strLayout.find('"', nPos + 2) - nPos - 2);
        XR_CHECK(objEn.contains(strKey));
    }
}

XR_TEST(panels, shipped_config_parses)
{
    const panels::ConfigResult objConfig = panels::LoadPanelConfig(kObjAssets / "panels.json");
    XR_CHECK(objConfig.error.empty());
    XR_CHECK(objConfig.panels.size() == 4);
    XR_CHECK(objConfig.panels[3].kind == panels::PanelKind::Keyboard && !objConfig.panels[3].visible);
    const panels::PanelSpec& objDash = objConfig.panels[0];
    XR_CHECK(objDash.id == "dashboard" && objDash.anchor == panels::Anchor::LeftWrist && objDash.kind == panels::PanelKind::Ui);
    XR_CHECK(std::filesystem::exists(objDash.layout));
    XR_CHECK(objConfig.panels[1].kind == panels::PanelKind::Desktop && objConfig.panels[1].curvature > 0.0f);
    XR_CHECK_NEAR(objConfig.panels[1].pose[1][3], 1.45, 1e-6);
    const panels::PanelSpec& objMedia = objConfig.panels[2];
    XR_CHECK(std::filesystem::exists(objMedia.layout));
    XR_CHECK(objMedia.pixelWidth == 512 && objMedia.pixelHeight == 224);
    XR_CHECK(objMedia.pose[0][2] > 0.5f);
}

XR_TEST(panels, config_errors_name_the_panel)
{
    const auto fnBad = [](std::string_view svJson) { return panels::ParsePanelConfig(svJson, ".").error; };
    XR_CHECK(fnBad("{}").find("panels") != std::string::npos);
    XR_CHECK(fnBad(R"({"panels":[{"layout":"a.xrui"}]})").find("panels[0]") != std::string::npos);
    XR_CHECK(fnBad(R"({"panels":[{"id":"a","layout":"x"},{"id":"a","layout":"y"}]})").find("duplicate") != std::string::npos);
    XR_CHECK(fnBad(R"({"panels":[{"id":"a"}]})").find("layout") != std::string::npos);
    XR_CHECK(fnBad(R"({"panels":[{"id":"a","type":"web"}]})").find("unknown type") != std::string::npos);
    XR_CHECK(fnBad(R"({"panels":[{"id":"a","layout":"x","anchor":"head"}]})").find("unknown anchor") != std::string::npos);
    XR_CHECK(fnBad(R"({"panels":[{"id":"a","layout":"x","size":[1,1]}]})").find("size") != std::string::npos);
    const auto objOk = panels::ParsePanelConfig(R"({"panels":[{"id":"a","layout":"x","curvature":3,"width":0.001}]})", "base");
    XR_CHECK(objOk.error.empty());
    XR_CHECK_NEAR(objOk.panels[0].curvature, 0.5, 0.0);
    XR_CHECK_NEAR(objOk.panels[0].widthMeters, 0.05, 1e-6);
    XR_CHECK(objOk.panels[0].layout == std::filesystem::path{"base"} / "x");
}

XR_TEST(panels, layout_round_trips_through_disk)
{
    TempDir objDir;
    panels::LayoutState objLayout;
    objLayout["desktop"] = {panels::Anchor::World, xr::Translate(xr::Identity(), {0.25f, 1.5f, -1.2f}), 1.4f, 0.2f, false};
    objLayout["dashboard"] = {panels::Anchor::LeftWrist, xr::Identity(), 0.2f, 0.0f, true};
    const std::filesystem::path objFile = objDir.Path() / "nested" / "slot1.json";
    std::string strError;
    XR_CHECK(panels::SaveLayout(objFile, objLayout, &strError));
    XR_CHECK(strError.empty());
    const auto optLoaded = panels::LoadLayout(objFile, &strError);
    XR_CHECK(optLoaded.has_value());
    XR_CHECK(optLoaded->size() == 2);
    const panels::PanelState& objD = optLoaded->at("desktop");
    XR_CHECK(objD.anchor == panels::Anchor::World && !objD.visible);
    XR_CHECK_NEAR(objD.pose[0][3], 0.25, 1e-5);
    XR_CHECK_NEAR(objD.pose[2][3], -1.2, 1e-5);
    XR_CHECK_NEAR(objD.widthMeters, 1.4, 1e-6);
    XR_CHECK_NEAR(objD.curvature, 0.2, 1e-6);
    XR_CHECK(optLoaded->at("dashboard").anchor == panels::Anchor::LeftWrist);

    XR_CHECK(!panels::LoadLayout(objDir.Path() / "missing.json", &strError));
    XR_CHECK(strError.find("no saved layout") != std::string::npos);
    XR_CHECK(!panels::ParseLayout("{\"version\":1}", &strError));
    XR_CHECK(!panels::DefaultLayoutDirectory().empty());
}

XR_TEST(panels, curved_intersection_matches_flat_center_and_bends_edges)
{
    const xr::Matrix34 matPose = xr::StandingTransform({1.6f, 1.5f, 1.5f});
    const float fW = 1.6f;
    const float fH = 0.9f;
    const xr::Ray objCenter{{0.0f, 1.5f, 0.0f}, {0.0f, 0.0f, -1.0f}};
    const auto optFlat = xr::IntersectCurvedOverlay(matPose, fW, fH, 0.0f, objCenter, 10.0f);
    const auto optCurved = xr::IntersectCurvedOverlay(matPose, fW, fH, 0.15f, objCenter, 10.0f);
    XR_CHECK(optFlat && optCurved);
    XR_CHECK_NEAR(optCurved->u, 0.5, 1e-4);
    XR_CHECK_NEAR(optCurved->distance, optFlat->distance, 1e-4);

    const float fR = xr::CurvatureRadius(fW, 0.15f);
    const float fTheta = 0.3f * fW / fR;
    const xr::Vec3 vEdge{fR * std::sin(fTheta), 1.5f + 0.2f, -1.5f + (fR - fR * std::cos(fTheta))};
    const xr::Vec3 vOrigin{0.0f, 1.5f, 0.0f};
    const auto optEdgeHit = xr::IntersectCurvedOverlay(matPose, fW, fH, 0.15f, {vOrigin, vEdge - vOrigin}, 10.0f);
    XR_CHECK(optEdgeHit.has_value());
    XR_CHECK_NEAR(optEdgeHit->u, 0.8, 1e-3);
    XR_CHECK_NEAR(optEdgeHit->v, 0.5 - 0.2 / 0.9, 1e-3);
    XR_CHECK(optEdgeHit->point.z > -1.5f);

    XR_CHECK(!xr::IntersectCurvedOverlay(matPose, fW, fH, 0.15f, {vOrigin, {1.0f, 0.0f, -0.2f}}, 10.0f));
    const xr::Matrix34 matCursor = xr::CurvedCursorPose(matPose, fW, 0.15f, optEdgeHit->u, optEdgeHit->point, 0.0f);
    XR_CHECK(matCursor[0][2] < -0.1f);
    XR_CHECK_NEAR(matCursor[0][3], optEdgeHit->point.x, 1e-5);
}

XR_TEST(panels, inverse_yaw_frame_and_grid)
{
    const xr::Matrix34 matM = xr::Translate(xr::YawFrame({{{0.0f, 0.0f, 1.0f, 2.0f}, {0.0f, 1.0f, 0.0f, 1.7f}, {-1.0f, 0.0f, 0.0f, 3.0f}}}, 0.1f),
                                         {0.5f, 0.2f, -1.0f});
    const xr::Matrix34 matRound = xr::Compose(matM, xr::InverseRigid(matM));
    for (std::size_t nR = 0; nR < 3; ++nR) {
        for (std::size_t nC = 0; nC < 4; ++nC) {
            XR_CHECK_NEAR(matRound[nR][nC], xr::Identity()[nR][nC], 1e-5);
        }
    }

    const xr::Matrix34 matHeadLookingLeft{{{0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 1.7f}, {-1.0f, 0.0f, 0.0f, 0.0f}}};
    const xr::Matrix34 matFrame = xr::YawFrame(matHeadLookingLeft, 0.0f);
    XR_CHECK_NEAR(matFrame[0][2], 1.0, 1e-6);
    XR_CHECK_NEAR(matFrame[1][3], 0.0, 0.0);

    const std::vector<xr::Matrix34> vecGrid = xr::GridLayout(xr::StandingTransform({0.5f, 1.6f, 0.0f}), {{0.5f, 0.3f}, {1.0f, 0.6f}, {0.4f, 0.2f}}, 1.4f, 0.1f);
    XR_CHECK(vecGrid.size() == 3);
    XR_CHECK_NEAR(vecGrid[0][2][3], -1.4, 1e-5);
    XR_CHECK(vecGrid[0][0][3] < vecGrid[1][0][3]);
    XR_CHECK(vecGrid[0][1][3] > vecGrid[2][1][3]);
    XR_CHECK_NEAR(vecGrid[2][0][3], 0.0, 1e-5);
    XR_CHECK(xr::GridLayout(xr::Identity(), {}, 1.0f, 0.1f).empty());
}

XR_TEST(panels, laser_routes_between_panels_and_long_presses)
{
    Recorder objA{"a"};
    Recorder objB{"b"};
    xr::LaserPointer objLaser([&](int iTarget) -> xr::PointerSink* { return iTarget == 0 ? &objA : (iTarget == 1 ? &objB : nullptr); });
    objLaser.Update(Aim(0, 0.5f, false, 0.0));
    objLaser.Update(Aim(1, 0.5f, false, 0.01));
    XR_CHECK((objA.m_vecLog == std::vector<std::string>{"a:move", "a:leave"}));
    XR_CHECK((objB.m_vecLog == std::vector<std::string>{"b:move"}));

    objLaser.Update(Aim(1, 0.5f, true, 0.02));
    objLaser.Update(Aim(0, 0.6f, true, 0.1));
    XR_CHECK(objB.m_vecLog.back() == "b:down");
    XR_CHECK(objA.m_vecLog.size() == 2);
    objLaser.Update(Aim(1, 0.505f, true, 0.7));
    XR_CHECK(objB.m_vecLog.back() == "b:long");
    objLaser.Update(Aim(1, 0.505f, true, 1.5));
    XR_CHECK(std::count(objB.m_vecLog.begin(), objB.m_vecLog.end(), "b:long") == 1);
    objLaser.Update(Aim(1, 0.505f, false, 1.6));
    XR_CHECK(objB.m_vecLog.back() == "b:up");

    xr::LaserFrame objAlt = Aim(1, 0.5f, false, 2.0);
    objAlt[xr::Hand::Right].rightClick = true;
    XR_CHECK(objLaser.Update(objAlt).altClicked);
    XR_CHECK(objB.m_vecLog.back() == "b:right");
    XR_CHECK(!objLaser.Update(objAlt).altClicked);
    objAlt[xr::Hand::Right].rightClick = false;
    objAlt[xr::Hand::Right].middleClick = true;
    objLaser.Update(objAlt);
    XR_CHECK(objB.m_vecLog.back() == "b:middle");

    objLaser.Update(Aim(1, 0.5f, true, 3.0));
    objLaser.Update(Aim(1, 0.9f, true, 3.8));
    XR_CHECK(std::count(objB.m_vecLog.begin(), objB.m_vecLog.end(), "b:long") == 1);
}

XR_TEST(desktop, uv_maps_to_monitor_pixels)
{
    const RECT rcMonitor{-1920, 0, 0, 1080};
    const POINT ptTl = desktop::UvToScreen(rcMonitor, {0.0f, 0.0f});
    const POINT ptMid = desktop::UvToScreen(rcMonitor, {0.5f, 0.5f});
    const POINT ptBr = desktop::UvToScreen(rcMonitor, {1.0f, 1.0f});
    const POINT ptClamped = desktop::UvToScreen(rcMonitor, {-3.0f, 7.0f});
    XR_CHECK(ptTl.x == -1920 && ptTl.y == 0);
    XR_CHECK(ptMid.x == -960 && ptMid.y == 540);
    XR_CHECK(ptBr.x == -1 && ptBr.y == 1079);
    XR_CHECK(ptClamped.x == -1920 && ptClamped.y == 1079);
}

XR_TEST(desktop, monitors_enumerate_primary_first)
{
    const auto vecMonitors = desktop::EnumerateMonitors();
    XR_CHECK(!vecMonitors.empty());
    XR_CHECK(vecMonitors.front().primary);
    XR_CHECK(vecMonitors.front().bounds.right > vecMonitors.front().bounds.left);
}

XR_TEST(desktop, capture_delivers_frames_of_monitor_size)
{
    if (!desktop::CaptureSupported()) {
        std::printf("         (Windows.Graphics.Capture unsupported: skipped)\n");
        return;
    }
    const D3DContext objD3d;
    desktop::DesktopCapture objCapture(objD3d.Device(), objD3d.Context(), 0);
    const RECT& rcBounds = objCapture.MonitorBounds();
    XR_CHECK(objCapture.Width() == static_cast<UINT>(rcBounds.right - rcBounds.left));
    XR_CHECK(objCapture.Height() == static_cast<UINT>(rcBounds.bottom - rcBounds.top));
    const D3D11_QUERY_DESC objQueryDesc{D3D11_QUERY_EVENT, 0};
    Microsoft::WRL::ComPtr<ID3D11Query> pSubmitted;
    XR_CHECK(SUCCEEDED(objD3d.Device()->CreateQuery(&objQueryDesc, &pSubmitted)));
    objD3d.Context()->End(pSubmitted.Get());
    const auto tpDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (objCapture.FrameCount() == 0 && std::chrono::steady_clock::now() < tpDeadline) {
        if (objCapture.Poll()) {
            break;
        }
        Sleep(15);
    }
    XR_CHECK(objCapture.FrameCount() > 0);
    // Check submission without the implicit flush that a staging texture readback can cause.
    const auto tpSubmitDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    HRESULT hrReady;
    do {
        hrReady = objD3d.Context()->GetData(pSubmitted.Get(), nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if (hrReady == S_FALSE) {
            Sleep(1);
        }
    } while (hrReady == S_FALSE && std::chrono::steady_clock::now() < tpSubmitDeadline);
    XR_CHECK(hrReady == S_OK);
    const xrtest::Image objImage = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objCapture.Texture());
    XR_CHECK(objImage.m_uWidth == objCapture.Width());
    std::set<std::uint32_t> setColors;
    for (std::size_t nIndex = 0; nIndex < objImage.m_vecPixels.size(); nIndex += 997) {
        const xrtest::Pixel& objP = objImage.m_vecPixels[nIndex];
        setColors.insert((static_cast<std::uint32_t>(objP.m_uR) << 16) | (static_cast<std::uint32_t>(objP.m_uG) << 8) | objP.m_uB);
    }
    XR_CHECK(setColors.size() > 1);
}

XR_TEST(desktop, desktop_input_tracks_left_button_state)
{
    desktop::DesktopInput objInput({0, 0, 100, 100});
    XR_CHECK(!objInput.LeftDown());
    objInput.PointerLeave();
    XR_CHECK(!objInput.LeftDown());
}

XR_TEST(tabs, dashboard_tabs_render_with_translations)
{
    const D3DContext objD3d;
    UiRenderer objRenderer(objD3d);
    ui::UiDocument objDoc{static_cast<float>(D3DContext::Width), static_cast<float>(D3DContext::Height)};
    XR_CHECK(objDoc.LoadFile(kObjAssets / "layouts" / "main.xrui"));
    objDoc.SetTranslations(ui::LoadTranslations(kObjAssets / "lang", "en-US"));
    objDoc.SetVariable("mode", std::string{"Wrist"});
    objDoc.SetVariable("time", std::string{"21:07"});
    objDoc.SetVariable("fps", 120.0);
    objDoc.SetVariable("media_title", std::string{"Midnight City"});
    objDoc.SetVariable("media_artist", std::string{"M83"});
    objDoc.SetVariable("media_play", std::string{"Pause"});
    objDoc.SetVariable("language", std::string{"en-US"});
    objDoc.SetVariable("last_action", std::string{"grid_view"});
    for (int iTab = 0; iTab < 5; ++iTab) {
        objDoc.SetVariable("tab", static_cast<double>(iTab));
        objDoc.UpdateLayout(objRenderer.Measurer());
        objRenderer.Render(objDoc);
        const xrtest::Image objImage = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture());
        xrtest::WritePng(std::filesystem::path{XROVERLAY_PREVIEW_PNG}.replace_filename("test_ui_tab_" + std::to_string(iTab) + ".png"), objImage);
        const ui::Widget& objPage = objDoc.FindById("tabs")->children[static_cast<std::size_t>(iTab)];
        XR_CHECK(objPage.rect.width > 0.0f && objPage.rect.y + objPage.rect.height <= 256.5f);
    }
    XR_CHECK(objDoc.FindById("status") == nullptr);
    XR_CHECK(!objDoc.IsReferenced("fps") && !objDoc.IsReferenced("mode") && !objDoc.IsReferenced("last_action"));
}

XR_TEST(panels, keys_fire_on_press_and_lookback_picks_pre_pull_point)
{
    ui::UiDocument objDoc{200.0f, 100.0f};
    XR_CHECK(objDoc.Load("row { button { id: a; width: fill; height: fill; on_press: pa } button { id: b; width: fill; height: fill; on_press: pb } }"));
    std::vector<std::string> vecFired;
    objDoc.SetActionHandler([&](const ui::ActionEvent& objE) { vecFired.push_back(objE.action); });
    objDoc.UpdateLayout(&ui::EstimateText);
    xr::LaserPointer objLaser(objDoc);
    objLaser.Update(Aim(0, 0.30f, false, 0.00));
    objLaser.Update(Aim(0, 0.31f, false, 0.02));
    objLaser.Update(Aim(0, 0.32f, false, 0.05));
    objLaser.Update(Aim(0, 0.70f, true, 0.06));
    XR_CHECK((vecFired == std::vector<std::string>{"pa"}));
    objLaser.Update(Aim(0, 0.70f, false, 0.08));
    XR_CHECK(vecFired.size() == 1);

    xr::LaserFrame objBoth = Aim(0, 0.80f, true, 0.20);
    objLaser.Update(Aim(0, 0.80f, false, 0.10));
    objLaser.Update(Aim(0, 0.80f, false, 0.15));
    objLaser.Update(objBoth);
    XR_CHECK(vecFired.back() == "pb");
    objBoth.time = 0.25;
    objBoth[xr::Hand::Left] = {true, true, {0.2f, 0.5f}, false, 0, false, false};
    objLaser.Update(objBoth);
    objBoth.time = 0.30;
    objBoth[xr::Hand::Left].trigger = true;
    objLaser.Update(objBoth);
    XR_CHECK((vecFired == std::vector<std::string>{"pa", "pb", "pa"}));
}

XR_TEST(panels, two_hand_pinch_scales_width_and_clamps)
{
    XR_CHECK_NEAR(xr::PinchWidth(1.0f, 0.4f, 0.8f), 2.0, 1e-6);
    XR_CHECK_NEAR(xr::PinchWidth(1.0f, 0.4f, 0.2f), 0.5, 1e-6);
    XR_CHECK_NEAR(xr::PinchWidth(1.0f, 0.4f, 0.4f), 1.0, 1e-6);
    XR_CHECK_NEAR(xr::PinchWidth(1.0f, 0.4f, 100.0f), xr::kMaxPanelWidth, 0.0);
    XR_CHECK_NEAR(xr::PinchWidth(0.2f, 0.5f, 0.0f), xr::kMinPanelWidth, 0.0);
    XR_CHECK_NEAR(xr::PinchWidth(0.3f, 0.0f, 1.0f), 0.3, 1e-6);
    XR_CHECK_NEAR(xr::Distance({0.0f, 0.0f, 0.0f}, {3.0f, 4.0f, 0.0f}), 5.0, 1e-6);
}
