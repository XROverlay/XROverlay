#include "test_framework.hpp"
#include "test_support.hpp"

#include "app/app_command_line.hpp"
#include "core/core_d3d_context.hpp"
#include "lang/lang_parser.hpp"
#include "ui/ui_localization.hpp"
#include "ui/ui_theme_library.hpp"
#include "ui/ui_theme_overrides.hpp"
#include "ui/ui_document.hpp"
#include "ui/ui_host.hpp"
#include "ui/ui_renderer.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <windows.h>

#ifndef XROVERLAY_SOURCE_DIR
#error "XROVERLAY_SOURCE_DIR must be defined"
#endif

namespace {

const std::filesystem::path kObjAssets = std::filesystem::path{XROVERLAY_SOURCE_DIR} / "assets";
constexpr std::array<const char*, 6> kRgThemes{"glass_dark", "imgui_dev", "kawaii_pastel", "cozy_latte", "cyber_hud", "retro_amber"};

constexpr std::string_view kSvMini = R"(theme "Mini"
accent: #FF0000
bg_panel: #102030
radius_control: 4
font_family: "Consolas"
button { bg: $accent; radius: $radius_control; color: #00FF00 }
text { color: $accent }
)";

ui::Color Rgba(std::uint32_t uC)
{
    return {static_cast<float>((uC >> 24) & 0xFF) / 255.0f, static_cast<float>((uC >> 16) & 0xFF) / 255.0f, static_cast<float>((uC >> 8) & 0xFF) / 255.0f,
            static_cast<float>(uC & 0xFF) / 255.0f};
}

bool Same(const ui::Color& objA, const ui::Color& objB)
{
    return std::abs(objA.r - objB.r) < 0.003f && std::abs(objA.g - objB.g) < 0.003f && std::abs(objA.b - objB.b) < 0.003f && std::abs(objA.a - objB.a) < 0.003f;
}

class TempThemes final {
public:
    TempThemes() : m_objDir(std::filesystem::temp_directory_path() / ("xro-themes-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64())))
    {
        std::filesystem::create_directories(m_objDir / "themes");
        std::filesystem::create_directories(m_objDir / "layouts");
    }
    ~TempThemes()
    {
        std::error_code objEc;
        std::filesystem::remove_all(m_objDir, objEc);
    }
    TempThemes(const TempThemes&) = delete;
    TempThemes& operator=(const TempThemes&) = delete;
    void Write(const std::filesystem::path& objRelative, std::string_view svText) const
    {
        std::ofstream(m_objDir / objRelative, std::ios::binary | std::ios::trunc) << svText;
    }
    [[nodiscard]] std::filesystem::path Path(const std::filesystem::path& objRelative) const { return m_objDir / objRelative; }

private:
    std::filesystem::path m_objDir;
};

}

XR_TEST(theme, theme_file_parses_tokens_and_defaults)
{
    const lang::ThemeParseResult objParsed = lang::ParseTheme(kSvMini);
    XR_CHECK(!objParsed.error);
    XR_CHECK(objParsed.theme->name == "Mini");
    XR_CHECK(objParsed.theme->Token("accent")->color == 0xFF0000FFu);
    XR_CHECK(objParsed.theme->Token("radius_control")->number == 4.0);
    XR_CHECK(objParsed.theme->Token("font_family")->text == "Consolas");
    XR_CHECK(objParsed.theme->defaults.size() == 2 && objParsed.theme->defaults[0].type == "button");
    XR_CHECK(objParsed.theme->defaults[0].Find("bg")->values[0].color == 0xFF0000FFu);

    const auto fnBad = [](std::string_view svS) { return lang::ParseTheme(svS).error; };
    XR_CHECK(fnBad("accent: $missing")->message.find("unknown constant") != std::string::npos);
    XR_CHECK(fnBad("a: 1\na: 2")->line == 2);
    XR_CHECK(fnBad("button { text { } }")->message.find("child") != std::string::npos);
    XR_CHECK(fnBad("{ }").has_value());
}

XR_TEST(theme, tokens_resolve_and_inline_properties_override)
{
    lang::Theme objTheme = *lang::ParseTheme(kSvMini).theme;
    ui::UiDocument objDoc{200.0f, 100.0f};
    objDoc.SetThemeResolver([&](std::string_view svName, std::string& strError) -> const lang::Theme* {
        if (svName == "mini") {
            return &objTheme;
        }
        strError = "nope";
        return nullptr;
    });
    XR_CHECK(objDoc.Load(R"(@theme "mini"
column { bg: $bg_panel
  button { id: themed; text: "a" }
  button { id: inline; text: "b"; bg: #0000FF; radius: 9 }
  text { id: label; text: "c" }
})"));
    XR_CHECK(objDoc.ActiveTheme() == "mini" && objDoc.FontFamily() == "Consolas");
    XR_CHECK(Same(*objDoc.Root()->style.bg, Rgba(0x102030FF)));
    const ui::Widget& objThemed = *objDoc.FindById("themed");
    XR_CHECK(Same(*objThemed.style.bg, Rgba(0xFF0000FF)) && objThemed.style.radius == 4.0f && Same(objThemed.style.color, Rgba(0x00FF00FF)));
    const ui::Widget& objInl = *objDoc.FindById("inline");
    XR_CHECK(Same(*objInl.style.bg, Rgba(0x0000FFFF)) && objInl.style.radius == 9.0f && Same(objInl.style.color, Rgba(0x00FF00FF)));
    XR_CHECK(Same(objDoc.FindById("label")->style.color, Rgba(0xFF0000FF)));

    XR_CHECK(objDoc.Load("@theme \"mini\"\nlet accent = #00FFFF\ntext { id: t; text: \"x\"; color: $accent }"));
    XR_CHECK(Same(objDoc.FindById("t")->style.color, Rgba(0x00FFFFFF)));

    XR_CHECK(!objDoc.Load("@theme \"nothere\"\ncolumn {}"));
    XR_CHECK(objDoc.LastError()->message == "nope" && objDoc.LastError()->line == 1);
    XR_CHECK(!objDoc.Load("column {}\n@theme \"mini\""));
    XR_CHECK(!objDoc.Load("@colour \"x\"\ncolumn {}"));
    XR_CHECK(!objDoc.Load("column { bg: $bg_panel }"));
    XR_CHECK(ui::ThemeFromAction(R"(set_theme("kawaii_pastel"))") == "kawaii_pastel");
    XR_CHECK(ui::ThemeFromAction("set_theme(cyber_hud)") == "cyber_hud");
    XR_CHECK(ui::ThemeFromAction(R"(set_theme("../x"))").empty());
    XR_CHECK(ui::ThemeFromAction("recenter").empty());
}

XR_TEST(theme, every_shipped_theme_defines_all_tokens)
{
    ui::ThemeLibrary objLibrary{kObjAssets / "themes"};
    XR_CHECK(objLibrary.Names().size() >= kRgThemes.size());
    for (const char* pchName : kRgThemes) {
        std::string strError;
        const lang::Theme* pTheme = objLibrary.Get(pchName, strError);
        XR_CHECK(pTheme != nullptr);
        if (!pTheme) {
            std::printf("         %s\n", strError.c_str());
            continue;
        }
        for (const char* pchToken : {"bg_panel", "bg_card", "bg_control", "bg_hover", "bg_active", "accent", "accent_secondary", "text_primary",
                                  "text_muted", "border_color", "border_width", "radius_panel", "radius_control", "padding", "gap", "font_family",
                                  "font_size"}) {
            XR_CHECK(pTheme->Token(pchToken) != nullptr);
        }
    }
    std::string strError;
    XR_CHECK(objLibrary.Get("glass_dark", strError)->Token("accent")->color == 0x38BDF8FFu);
    XR_CHECK(objLibrary.Get("imgui_dev", strError)->Token("font_family")->text == "Consolas");
    XR_CHECK(objLibrary.Get("kawaii_pastel", strError)->Token("radius_control")->number == 18.0);
    XR_CHECK(objLibrary.Get("cozy_latte", strError)->Token("text_primary")->color == 0x5C4332FFu);
    XR_CHECK(objLibrary.Get("cyber_hud", strError)->Token("radius_panel")->number == 0.0);
    XR_CHECK(objLibrary.Get("retro_amber", strError)->Token("bg_panel")->color == 0x0A0804F5u);
    XR_CHECK(!objLibrary.Get("missing_theme", strError) && strError.find("unknown theme") != std::string::npos);
    XR_CHECK(!objLibrary.Get("..\\evil", strError));
}

XR_TEST(theme, runtime_switch_keeps_state_and_rerenders_pixels)
{
    const D3DContext objD3d;
    UiHost::Options objOptions;
    objOptions.log = false;
    objOptions.liveClock = false;
    UiHost objHost(objD3d, kObjAssets / "layouts" / "main.xrui", objOptions);
    objHost.Document().SetTranslations(ui::LoadTranslations(kObjAssets / "lang", "en-US"));
    XR_CHECK(objHost.Document().ActiveTheme() == "glass_dark");
    XR_CHECK(objHost.Tick());
    XR_CHECK(!objHost.Tick());
    objHost.Document().SetVariable("tab", 3.0);
    XR_CHECK(objHost.Tick());
    const xrtest::Image objBefore = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture());

    std::vector<std::string> vecSeen;
    objHost.SetActionHandler([&](const ui::ActionEvent& objE) { vecSeen.push_back(objE.action); });
    static_cast<void>(objHost.Tick());
    const ui::Widget& objKawaii = *objHost.Document().FindById("theme_kawaii_pastel");
    XR_CHECK(objKawaii.onClick == R"(set_theme("kawaii_pastel"))");
    const xr::Uv uvAt{(objKawaii.rect.x + objKawaii.rect.width * 0.5f) / objHost.Document().Width(),
                    (objKawaii.rect.y + objKawaii.rect.height * 0.5f) / objHost.Document().Height()};
    objHost.PointerMove(uvAt);
    objHost.PointerDown(uvAt);
    objHost.PointerUp(uvAt);
    XR_CHECK(vecSeen.size() == 1);
    XR_CHECK(objHost.Document().ActiveTheme() == "kawaii_pastel");
    XR_CHECK_NEAR(objHost.Document().Number("tab", -1.0), 3.0, 0.0);
    XR_CHECK(objHost.Tick());
    const xrtest::Image objAfter = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture());
    const xrtest::Pixel& objB = objBefore.At(8, 200);
    const xrtest::Pixel& objA = objAfter.At(8, 200);
    XR_CHECK(objB.m_uR < 60 && objA.m_uR > 200);
    XR_CHECK(!objHost.Tick());

    XR_CHECK(!objHost.SetTheme("not_a_theme"));
    XR_CHECK(objHost.Document().ActiveTheme() == "kawaii_pastel");
    XR_CHECK(objHost.SetTheme("kawaii_pastel"));
    XR_CHECK(!objHost.Tick());
}

XR_TEST(theme, theme_file_edits_hot_reload)
{
    TempThemes objTemp;
    objTemp.Write("themes/live.xrtheme", "bg_panel: #FF0000FF\n");
    objTemp.Write("layouts/l.xrui", "@theme \"live\"\ncolumn { id: root; bg: $bg_panel }\n");
    const D3DContext objD3d;
    UiHost::Options objOptions;
    objOptions.log = false;
    objOptions.liveClock = false;
    UiHost objHost(objD3d, objTemp.Path("layouts/l.xrui"), objOptions);
    XR_CHECK(objHost.Tick());
    XR_CHECK(xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture()).At(10, 10).m_uR > 240);
    objTemp.Write("themes/live.xrtheme", "bg_panel: #0000FFFF\n");
    bool bReloaded = false;
    for (int iIndex = 0; iIndex < 200 && !bReloaded; ++iIndex) {
        Sleep(10);
        bReloaded = objHost.Tick();
    }
    XR_CHECK(bReloaded);
    const xrtest::Pixel objP = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture()).At(10, 10);
    XR_CHECK(objP.m_uB > 240 && objP.m_uR < 10);
}

XR_TEST(theme, all_six_themes_render_dashboard)
{
    const D3DContext objD3d;
    std::vector<xrtest::Pixel> vecPanels;
    for (const char* pchName : kRgThemes) {
        UiHost::Options objOptions;
        objOptions.log = false;
        objOptions.liveClock = false;
        objOptions.theme = pchName;
        UiHost objHost(objD3d, kObjAssets / "layouts" / "main.xrui", objOptions);
        ui::UiDocument& objDoc = objHost.Document();
        XR_CHECK(objDoc.ActiveTheme() == pchName);
        objDoc.SetTranslations(ui::LoadTranslations(kObjAssets / "lang", "en-US"));
        objDoc.SetVariable("time", std::string{"21:07"});
        objDoc.SetVariable("tab", 3.0);
        objDoc.SetVariable("language", std::string{"en-US"});
        XR_CHECK(objHost.Tick());
        const xrtest::Image objImage = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture());
        xrtest::WritePng(std::filesystem::path{XROVERLAY_PREVIEW_PNG}.replace_filename(std::string{"test_theme_"} + pchName + ".png"), objImage);
        const ui::Widget& objPage = objDoc.FindById("tabs")->children[3];
        XR_CHECK(objPage.rect.y + objPage.rect.height <= 256.5f);
        XR_CHECK(objDoc.FindById("theme_list")->rect.width > 0.0f && objDoc.FindById("swatch_5")->rect.width > 0.0f);
        XR_CHECK(objDoc.ResolveText(*objDoc.FindById("theme_title")) != "--");
        XR_CHECK_NEAR(objDoc.Number(std::string{"sel_"} + pchName, -1.0), 1.0, 0.0);
        vecPanels.push_back(objImage.At(6, 200));
    }
    for (std::size_t nIndex = 0; nIndex < vecPanels.size(); ++nIndex) {
        for (std::size_t nColumn = nIndex + 1; nColumn < vecPanels.size(); ++nColumn) {
            const xrtest::Pixel& objA = vecPanels[nIndex];
            const xrtest::Pixel& objB = vecPanels[nColumn];
            const bool bDiffers = objA.m_uR != objB.m_uR || objA.m_uG != objB.m_uG || objA.m_uB != objB.m_uB || objA.m_uA != objB.m_uA;
            XR_CHECK(bDiffers);
        }
    }
}

XR_TEST(theme, cli_theme_flag)
{
    const std::array<std::string_view, 3> rgArgs{"--preview", "--theme", "cyber_hud"};
    const app::ParseResult objR = app::ParseCommandLine(rgArgs);
    XR_CHECK(objR.Ok() && objR.options.theme == "cyber_hud");
    const std::array<std::string_view, 1> rgEq{"--theme=retro_amber"};
    XR_CHECK(app::ParseCommandLine(rgEq).options.theme == "retro_amber");
    const std::array<std::string_view, 1> rgMissing{"--theme"};
    XR_CHECK(!app::ParseCommandLine(rgMissing).Ok());
    XR_CHECK(app::Usage().find("--theme") != std::string_view::npos);
}

XR_TEST(theme, per_theme_config_persists_and_stays_per_theme)
{
    TempThemes objTemp;
    const D3DContext objD3d;
    UiHost::Options objOptions;
    objOptions.log = false;
    objOptions.liveClock = false;
    objOptions.themeDirectory = kObjAssets / "themes";
    objOptions.overrides = std::make_shared<ui::ThemeOverrides>(objTemp.Path("user"));
    UiHost objHost(objD3d, kObjAssets / "layouts" / "main.xrui", objOptions);
    ui::UiDocument& objDoc = objHost.Document();
    XR_CHECK(objDoc.ActiveTheme() == "glass_dark");
    XR_CHECK_NEAR(objDoc.Number("sel_glass_dark", -1.0), 1.0, 0.0);
    XR_CHECK_NEAR(objDoc.Number("sel_retro_amber", -1.0), 0.0, 0.0);
    XR_CHECK_NEAR(objDoc.Number("cfg_radius", -1.0), 8.0, 0.0);
    XR_CHECK_NEAR(objDoc.Number("cfg_borders", -1.0), 1.0, 0.0);
    XR_CHECK(objDoc.ResolveText(*objDoc.FindById("theme_title")) == "Glass Dark");
    XR_CHECK(objHost.Tick());

    objDoc.SetVariable("tab", 3.0);
    XR_CHECK(objHost.Tick());
    const ui::Widget& objSwatch = *objDoc.FindById("swatch_2");
    const xr::Uv uvAt{(objSwatch.rect.x + objSwatch.rect.width * 0.5f) / objDoc.Width(), (objSwatch.rect.y + objSwatch.rect.height * 0.5f) / objDoc.Height()};
    objHost.PointerMove(uvAt);
    objHost.PointerDown(uvAt);
    objHost.PointerUp(uvAt);
    XR_CHECK(objHost.Tick());
    std::string strError;
    XR_CHECK(objHost.Themes().Get("glass_dark", strError)->Token("accent")->color == 0x34D399FFu);
    XR_CHECK(Same(objDoc.FindById("tabs")->style.accent, Rgba(0x34D399FFu)));
    XR_CHECK(std::filesystem::exists(objTemp.Path("user/glass_dark.xrtheme")));

    const ui::Widget& objBorders = *objDoc.FindById("theme_borders");
    const xr::Uv uvB{(objBorders.rect.x + 6.0f) / objDoc.Width(), (objBorders.rect.y + objBorders.rect.height * 0.5f) / objDoc.Height()};
    objHost.PointerMove(uvB);
    objHost.PointerDown(uvB);
    objHost.PointerUp(uvB);
    XR_CHECK(objHost.Tick());
    XR_CHECK(objHost.Themes().Get("glass_dark", strError)->Token("border_width")->number == 0.0);
    XR_CHECK_NEAR(objDoc.Number("cfg_borders", -1.0), 0.0, 0.0);
    XR_CHECK(objDoc.Root()->style.borderWidth == 0.0f);

    const ui::Widget& objSlider = *objDoc.FindById("theme_radius");
    const ui::SliderGeometry objG = ui::SliderGeometryFor(objSlider);
    objHost.PointerMove({objG.left / objDoc.Width(), objG.centerY / objDoc.Height()});
    objHost.PointerDown({objG.left / objDoc.Width(), objG.centerY / objDoc.Height()});
    XR_CHECK(objHost.Themes().Get("glass_dark", strError)->Token("radius_control")->number == 8.0);
    objHost.PointerUp({objG.left / objDoc.Width(), objG.centerY / objDoc.Height()});
    XR_CHECK(objHost.Tick());
    XR_CHECK(objHost.Themes().Get("glass_dark", strError)->Token("radius_control")->number == 0.0);
    XR_CHECK(objHost.Themes().Get("glass_dark", strError)->Token("radius_panel")->number == 0.0);
    XR_CHECK(objDoc.Root()->style.radius == 0.0f);

    XR_CHECK(objHost.SetTheme("cozy_latte"));
    XR_CHECK(objHost.Themes().Get("cozy_latte", strError)->Token("accent")->color == 0xE07A5FFFu);
    XR_CHECK_NEAR(objDoc.Number("cfg_radius", -1.0), 12.0, 0.0);
    XR_CHECK(objHost.SetTheme("glass_dark"));
    XR_CHECK_NEAR(objDoc.Number("cfg_radius", -1.0), 0.0, 0.0);

    {
        UiHost objSecond(objD3d, kObjAssets / "layouts" / "main.xrui", [&] {
            UiHost::Options objO = objOptions;
            objO.overrides = std::make_shared<ui::ThemeOverrides>(objTemp.Path("user"));
            return objO;
        }());
        XR_CHECK(objSecond.Themes().Get("glass_dark", strError)->Token("accent")->color == 0x34D399FFu);
    }

    static_cast<void>(objHost.Tick());
    const ui::Widget& objReset = *objDoc.FindById("theme_reset");
    XR_CHECK(objReset.rect.width > 0.0f);
    const xr::Uv uvR{(objReset.rect.x + objReset.rect.width * 0.5f) / objDoc.Width(), (objReset.rect.y + objReset.rect.height * 0.5f) / objDoc.Height()};
    objHost.PointerMove(uvR);
    objHost.PointerDown(uvR);
    objHost.PointerUp(uvR);
    XR_CHECK(objHost.Tick());
    XR_CHECK(objHost.Themes().Get("glass_dark", strError)->Token("accent")->color == 0x38BDF8FFu);
    XR_CHECK(!std::filesystem::exists(objTemp.Path("user/glass_dark.xrtheme")));
    XR_CHECK_NEAR(objDoc.Number("cfg_radius", -1.0), 8.0, 0.0);

    lang::TokenMap objOverride;
    objOverride["accent"] = ui::ColorToken(0x112233FFu);
    const lang::ThemeParseResult objLayered = lang::ParseTheme("accent: #FF0000\nbutton { bg: $accent }\n", &objOverride);
    XR_CHECK(objLayered.theme->defaults[0].Find("bg")->values[0].color == 0x112233FFu);
}
