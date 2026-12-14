#include "test_framework.hpp"
#include "test_support.hpp"

#include "core/core_d3d_context.hpp"
#include "keyboard/keyboard_key_sound.hpp"
#include "keyboard/keyboard_controller.hpp"
#include "keyboard/keyboard_model.hpp"
#include "keyboard/keyboard_system_keyboard.hpp"
#include "ui/ui_document.hpp"
#include "ui/ui_renderer.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <windows.h>

#ifndef XROVERLAY_SOURCE_DIR
#error "XROVERLAY_SOURCE_DIR must be defined"
#endif

namespace {

std::string FakeLabel(std::uint16_t uSc, bool bShift, bool bCaps)
{
    static const std::map<std::uint16_t, char> mapLetters{{std::uint16_t{0x10}, 'q'}, {std::uint16_t{0x1E}, 'a'}, {std::uint16_t{0x2C}, 'z'}, {std::uint16_t{0x02}, '1'}};
    const auto itIt = mapLetters.find(uSc);
    if (itIt == mapLetters.end()) {
        return "?";
    }
    char chC = itIt->second;
    if (chC >= 'a' && chC <= 'z' && (bShift != bCaps)) {
        chC = static_cast<char>(chC - 'a' + 'A');
    } else if (chC == '1' && bShift) {
        chC = '!';
    }
    return std::string(1, chC);
}

std::size_t IndexOf(const keyboard::KeyboardState& objState, std::uint16_t uScancode, keyboard::KeyKind eKind = keyboard::KeyKind::Char)
{
    for (std::size_t nIndex = 0; nIndex < objState.KeyCount(); ++nIndex) {
        if (objState.KeyAt(nIndex).scancode == uScancode && objState.KeyAt(nIndex).kind == eKind) {
            return nIndex;
        }
    }
    throw xrtest::Failure{"key not found", __FILE__, __LINE__};
}

std::size_t IndexOfKind(const keyboard::KeyboardState& objState, keyboard::KeyKind eKind)
{
    for (std::size_t nIndex = 0; nIndex < objState.KeyCount(); ++nIndex) {
        if (objState.KeyAt(nIndex).kind == eKind) {
            return nIndex;
        }
    }
    throw xrtest::Failure{"key kind not found", __FILE__, __LINE__};
}

struct Rig {
    std::vector<std::vector<keyboard::Stroke>> m_vecSent;
    int m_iClicks = 0;
    keyboard::KeyboardController m_objKb;

    explicit Rig(bool bIso = false)
        : m_objKb(bIso, FakeLabel, {}, [this](std::span<const keyboard::Stroke> spS) { m_vecSent.emplace_back(spS.begin(), spS.end()); }, [this] { ++m_iClicks; })
    {
    }

    bool Press(std::size_t nIndex) { return m_objKb.Handle({"key_" + std::to_string(nIndex), "", 0.0}); }
};

}

XR_TEST(keyboard, rows_are_balanced_for_ansi_and_iso)
{
    for (const bool bIso : {false, true}) {
        const auto vecRows = keyboard::BuildRows(bIso);
        XR_CHECK(vecRows.size() == 5);
        for (const keyboard::Row& objRow : vecRows) {
            float fUnits = 0.0f;
            for (const keyboard::Key& objInner : objRow) {
                fUnits += objInner.units;
            }
            XR_CHECK_NEAR(fUnits, 15.0, 1e-4);
        }
        bool bHasIsoKey = false;
        for (const keyboard::Row& objRow : vecRows) {
            for (const keyboard::Key& objInner : objRow) {
                bHasIsoKey = bHasIsoKey || objInner.scancode == 0x56;
            }
        }
        XR_CHECK(bHasIsoKey == bIso);
    }
}

XR_TEST(keyboard, shift_is_one_shot_then_locks)
{
    Rig objR;
    const auto& objSt = objR.m_objKb.State();
    const std::size_t nQ = IndexOf(objSt, 0x10);
    const std::size_t nShift = IndexOf(objSt, 0x2A, keyboard::KeyKind::Shift);
    XR_CHECK(objSt.Label(nQ) == "q");
    XR_CHECK(objR.Press(nShift));
    XR_CHECK(objR.m_vecSent.empty());
    XR_CHECK(objSt.Label(nQ) == "Q");
    XR_CHECK(objR.Press(nQ));
    XR_CHECK((objR.m_vecSent.back() == std::vector<keyboard::Stroke>{{0x2A, false, true}, {0x10, false, true}, {0x10, false, false}, {0x2A, false, false}}));
    XR_CHECK(!objSt.Shift());
    XR_CHECK(objR.m_objKb.Typed() == "Q");

    XR_CHECK(objR.Press(nShift));
    XR_CHECK(objR.Press(nShift));
    XR_CHECK(objSt.ShiftLocked());
    XR_CHECK(objR.Press(nQ));
    XR_CHECK(objR.Press(nQ));
    XR_CHECK(objSt.Shift());
    XR_CHECK(objR.m_objKb.Typed() == "QQQ");
    XR_CHECK(objR.Press(nShift));
    XR_CHECK(!objSt.Shift() && !objSt.ShiftLocked());
    XR_CHECK(objR.m_iClicks == 7);
}

XR_TEST(keyboard, ctrl_combo_caps_and_arrows)
{
    Rig objR;
    const auto& objSt = objR.m_objKb.State();
    XR_CHECK(objR.Press(IndexOfKind(objSt, keyboard::KeyKind::Ctrl)));
    XR_CHECK(objR.Press(IndexOf(objSt, 0x1E)));
    XR_CHECK((objR.m_vecSent.back() == std::vector<keyboard::Stroke>{{0x1D, false, true}, {0x1E, false, true}, {0x1E, false, false}, {0x1D, false, false}}));
    XR_CHECK(objR.m_objKb.Typed().empty());
    XR_CHECK(!objSt.Ctrl());

    XR_CHECK(objR.Press(IndexOfKind(objSt, keyboard::KeyKind::Caps)));
    XR_CHECK(objSt.Caps() && objR.m_vecSent.back().size() == 2 && objR.m_vecSent.back()[0].scancode == 0x3A);
    XR_CHECK(objSt.Label(IndexOf(objSt, 0x1E)) == "A");

    XR_CHECK(objR.Press(IndexOfKind(objSt, keyboard::KeyKind::Left)));
    XR_CHECK(objR.m_vecSent.back()[0].extended && objR.m_vecSent.back()[0].scancode == 0x4B);

    XR_CHECK(objR.Press(IndexOfKind(objSt, keyboard::KeyKind::Hide)));
    XR_CHECK(objR.m_objKb.TakeHide());
    XR_CHECK(!objR.m_objKb.TakeHide());

    XR_CHECK(!objR.m_objKb.Handle({"key_999", "", 0.0}));
    XR_CHECK(!objR.m_objKb.Handle({"key_x", "", 0.0}));
    XR_CHECK(!objR.m_objKb.Handle({"recenter", "", 0.0}));
}

XR_TEST(keyboard, simultaneous_modifiers_release_in_reverse_order)
{
    Rig objR;
    const auto& objState = objR.m_objKb.State();
    XR_CHECK(objR.Press(IndexOfKind(objState, keyboard::KeyKind::Shift)));
    XR_CHECK(objR.Press(IndexOfKind(objState, keyboard::KeyKind::Alt)));
    XR_CHECK(objR.Press(IndexOfKind(objState, keyboard::KeyKind::Ctrl)));
    XR_CHECK(objR.Press(IndexOf(objState, 0x1E)));

    const std::vector<keyboard::Stroke> vecExpected{
        {0x1D, false, true}, {0x38, false, true}, {0x2A, false, true}, {0x1E, false, true},
        {0x1E, false, false}, {0x2A, false, false}, {0x38, false, false}, {0x1D, false, false},
    };
    XR_CHECK(objR.m_vecSent.size() == 1);
    XR_CHECK(objR.m_vecSent.front() == vecExpected);
    XR_CHECK(!objState.Ctrl() && !objState.Alt() && !objState.Shift());
}

XR_TEST(keyboard, typing_recalculates_key_labels_only_when_modifiers_change)
{
    unsigned uLabelCalls = 0;
    keyboard::KeyboardController objKb(false, [&](std::uint16_t uScancode, bool bShift, bool bCaps) {
        ++uLabelCalls;
        return FakeLabel(uScancode, bShift, bCaps);
    }, {}, nullptr, nullptr);
    ui::UiDocument objDoc{400.0f, 200.0f};
    const auto& objState = objKb.State();
    const std::size_t nQ = IndexOf(objState, 0x10);
    const std::size_t nShift = IndexOfKind(objState, keyboard::KeyKind::Shift);
    const auto fnPress = [&](std::size_t nIndex) {
        return objKb.HandleAndPublish({"key_" + std::to_string(nIndex), "", 0.0}, objDoc);
    };
    objKb.Publish(objDoc);

    uLabelCalls = 0;
    XR_CHECK(fnPress(nQ));
    XR_CHECK(uLabelCalls == 1);
    XR_CHECK(*objDoc.Variable("typed") == ui::VarValue{std::string{"q"}});
    XR_CHECK(*objDoc.Variable(keyboard::KeyVariable(nQ)) == ui::VarValue{std::string{"q"}});

    uLabelCalls = 0;
    XR_CHECK(fnPress(nShift));
    XR_CHECK(uLabelCalls > 1);
    XR_CHECK(*objDoc.Variable(keyboard::KeyVariable(nQ)) == ui::VarValue{std::string{"Q"}});
    XR_CHECK(fnPress(nQ));
    XR_CHECK(*objDoc.Variable("typed") == ui::VarValue{std::string{"qQ"}});
    XR_CHECK(*objDoc.Variable(keyboard::KeyVariable(nQ)) == ui::VarValue{std::string{"q"}});
}

XR_TEST(keyboard, typed_preview_and_word_delete)
{
    Rig objR;
    const auto& objSt = objR.m_objKb.State();
    for (const std::uint16_t uSc : std::initializer_list<std::uint16_t>{0x10, 0x1E, 0x2C}) {
        XR_CHECK(objR.Press(IndexOf(objSt, uSc)));
    }
    XR_CHECK(objR.Press(IndexOfKind(objSt, keyboard::KeyKind::Space)));
    XR_CHECK(objR.Press(IndexOf(objSt, 0x02)));
    XR_CHECK(objR.m_objKb.Typed() == "qaz 1");
    XR_CHECK(objR.Press(IndexOfKind(objSt, keyboard::KeyKind::Backspace)));
    XR_CHECK(objR.m_objKb.Typed() == "qaz ");
    XR_CHECK(objR.m_objKb.Handle({"word_delete", "", 0.0}));
    XR_CHECK(objR.m_objKb.Typed().empty());
    XR_CHECK(objR.m_vecSent.back().size() == 4 && objR.m_vecSent.back()[0].scancode == 0x1D && objR.m_vecSent.back()[1].scancode == 0x0E);
    for (int iIndex = 0; iIndex < 60; ++iIndex) {
        XR_CHECK(objR.Press(IndexOf(objSt, 0x1E)));
    }
    XR_CHECK(objR.m_objKb.Typed().size() == 40);
    XR_CHECK(objR.Press(IndexOfKind(objSt, keyboard::KeyKind::Enter)));
    XR_CHECK(objR.m_objKb.Typed().empty());
}

XR_TEST(keyboard, config_parses_and_overrides_labels)
{
    std::string strError;
    const keyboard::Config objC = keyboard::ParseConfig(R"({"sounds":false,"volume":3,"layout":"00000407","iso":true,"sound_file":"tick.wav","labels":{"0x10":"Q!","16x":"bad"}})", &strError);
    XR_CHECK(!objC.sounds);
    XR_CHECK_NEAR(objC.volume, 1.0, 0.0);
    XR_CHECK(objC.forceLayout == "00000407" && objC.iso == true && objC.soundFile == "tick.wav");
    XR_CHECK(objC.labels.size() == 1 && objC.labels.at(0x10) == "Q!");
    XR_CHECK(strError.find("16x") != std::string::npos);
    XR_CHECK(keyboard::ParseConfig("[]", &strError).forceLayout == "auto");

    keyboard::KeyboardController objKb(false, FakeLabel, objC.labels, nullptr, nullptr);
    XR_CHECK(objKb.State().Label(IndexOf(objKb.State(), 0x10)) == "Q!");

    const keyboard::Config objShipped = keyboard::ParseConfig([] {
        std::ifstream f(std::filesystem::path{XROVERLAY_SOURCE_DIR} / "assets" / "keyboard.json");
        return std::string{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    }(), &strError);
    XR_CHECK(objShipped.forceLayout == "auto" && objShipped.sounds);
}

XR_TEST(keyboard, system_layout_labels)
{
    const HKL hUs = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
    XR_CHECK(hUs != nullptr);
    XR_CHECK(keyboard::KeyLabel(hUs, 0x10, false, false) == "q");
    XR_CHECK(keyboard::KeyLabel(hUs, 0x10, true, false) == "Q");
    XR_CHECK(keyboard::KeyLabel(hUs, 0x10, false, true) == "Q");
    XR_CHECK(keyboard::KeyLabel(hUs, 0x02, true, false) == "!");
    XR_CHECK(!keyboard::DefaultIso(hUs));
    const HKL hDe = LoadKeyboardLayoutW(L"00000407", KLF_NOTELLSHELL);
    XR_CHECK(hDe != nullptr);
    XR_CHECK(keyboard::KeyLabel(hDe, 0x15, false, false) == "z");
    XR_CHECK(keyboard::KeyLabel(hDe, 0x0D, false, false) == "\xC2\xB4");
    XR_CHECK(keyboard::KeyLabel(hDe, 0x15, false, false) == "z");
    XR_CHECK(keyboard::DefaultIso(hDe));
    XR_CHECK(!keyboard::DescribeLayout(hDe).name.empty());
    XR_CHECK(keyboard::ActiveLayout() != nullptr);
}

XR_TEST(keyboard, strokes_become_scancode_inputs)
{
    const std::vector<keyboard::Stroke> vecStrokes{{0x4B, true, true}, {0x4B, true, false}};
    const std::vector<INPUT> vecInputs = keyboard::ToInputs(vecStrokes);
    XR_CHECK(vecInputs.size() == 2 && vecInputs[0].type == INPUT_KEYBOARD && vecInputs[0].ki.wScan == 0x4B);
    XR_CHECK(vecInputs[0].ki.dwFlags == (KEYEVENTF_SCANCODE | KEYEVENTF_EXTENDEDKEY));
    XR_CHECK(vecInputs[1].ki.dwFlags == (KEYEVENTF_SCANCODE | KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP));
    XR_CHECK(keyboard::Inject({}) == 0);
}

XR_TEST(keyboard, click_sound_is_valid_wav_and_scales)
{
    std::vector<std::uint8_t> vecWav = keyboard::SynthesizeClick(44100, 1.0f, 2);
    const auto optInfo = keyboard::ParseWav(vecWav);
    XR_CHECK(optInfo && optInfo->channels == 1 && optInfo->sampleRate == 44100 && optInfo->bitsPerSample == 16);
    XR_CHECK(optInfo->dataOffset + optInfo->dataSize == vecWav.size());
    const auto fnPeak = [&] {
        int iM = 0;
        for (std::size_t nIndex = optInfo->dataOffset; nIndex + 1 < vecWav.size(); nIndex += 2) {
            iM = std::max(iM, std::abs(static_cast<int>(static_cast<std::int16_t>(vecWav[nIndex] | (vecWav[nIndex + 1] << 8)))));
        }
        return iM;
    };
    const int iLoud = fnPeak();
    XR_CHECK(iLoud > 8000);
    XR_CHECK(keyboard::ScaleVolume(vecWav, 0.25f));
    XR_CHECK(std::abs(fnPeak() - iLoud / 4) < 3);
    XR_CHECK(keyboard::SynthesizeClick(44100, 1.0f, 1) != keyboard::SynthesizeClick(44100, 1.0f, 2));
    XR_CHECK(!keyboard::ParseWav({'R', 'I', 'F', 'F'}));

    std::string strError;
    const keyboard::KeySound objMissing(std::filesystem::path{"definitely_missing.wav"}, 0.5f, &strError);
    XR_CHECK(!objMissing.Custom() && objMissing.VariantCount() == 4 && !strError.empty());
    const auto objPath = std::filesystem::temp_directory_path() / ("xro-click-" + std::to_string(GetCurrentProcessId()) + ".wav");
    {
        std::ofstream objF(objPath, std::ios::binary);
        objF.write(reinterpret_cast<const char*>(vecWav.data()), static_cast<std::streamsize>(vecWav.size()));
    }
    strError.clear();
    const keyboard::KeySound objCustom(objPath, 0.5f, &strError);
    XR_CHECK(objCustom.Custom() && strError.empty());
    std::filesystem::remove(objPath);
}

XR_TEST(keyboard, generated_layout_renders)
{
    const D3DContext objD3d;
    UiRenderer objRenderer(objD3d);
    const HKL hUs = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
    keyboard::KeyboardController objKb(true, keyboard::LabelsFor(hUs), {}, nullptr, nullptr);
    objKb.SetLayout(keyboard::LabelsFor(hUs), "English (United States)");
    ui::UiDocument objDoc{static_cast<float>(D3DContext::Width), static_cast<float>(D3DContext::Height)};
    ui::ThemeLibrary objThemes{std::filesystem::path{XROVERLAY_SOURCE_DIR} / "assets" / "themes"};
    objDoc.SetThemeResolver([&](std::string_view svName, std::string& strError) { return objThemes.Get(svName, strError); });
    XR_CHECK(objDoc.Load(objKb.Xrui()));
    std::vector<ui::ActionEvent> vecEvents;
    objDoc.SetActionHandler([&](const ui::ActionEvent& objE) {
        vecEvents.push_back(objE);
        XR_CHECK(objKb.Handle(objE));
        objKb.Publish(objDoc);
    });
    objKb.Publish(objDoc);
    objDoc.UpdateLayout(objRenderer.Measurer());
    const ui::Widget& objQ = *objDoc.FindById("key" + std::to_string(IndexOf(objKb.State(), 0x10)));
    XR_CHECK(objDoc.ResolveText(objQ) == "q");
    const ui::Widget& objSpace = *objDoc.FindById("key" + std::to_string(IndexOfKind(objKb.State(), keyboard::KeyKind::Space)));
    XR_CHECK(objSpace.rect.width > objQ.rect.width * 5.0f);
    const xr::Uv uvAt{(objQ.rect.x + objQ.rect.width * 0.5f) / objDoc.Width(), (objQ.rect.y + objQ.rect.height * 0.5f) / objDoc.Height()};
    objDoc.PointerMove(uvAt);
    objDoc.PointerDown(uvAt);
    objDoc.PointerUp(uvAt);
    XR_CHECK(vecEvents.size() == 1 && objKb.Typed() == "q");
    objDoc.UpdateLayout(objRenderer.Measurer());
    objRenderer.Render(objDoc);
    const xrtest::Image objImage = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objD3d.Texture());
    xrtest::WritePng(std::filesystem::path{XROVERLAY_PREVIEW_PNG}.replace_filename("test_keyboard.png"), objImage);
    XR_CHECK(objImage.At(static_cast<std::uint32_t>(objQ.rect.x + 3.0f), static_cast<std::uint32_t>(objQ.rect.y + objQ.rect.height * 0.5f)).m_uA > 200);
}
