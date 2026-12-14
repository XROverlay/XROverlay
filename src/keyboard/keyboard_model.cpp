#include "keyboard/keyboard_model.hpp"

#include "notify/notify_json.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <stdexcept>
#include <utility>

namespace keyboard {

namespace {

constexpr std::uint16_t kUShiftScan = 0x2A;
constexpr std::uint16_t kUCtrlScan = 0x1D;
constexpr std::uint16_t kUAltScan = 0x38;
constexpr std::uint16_t kUBackspaceScan = 0x0E;

Key Char(std::uint16_t uSc)
{
    return {KeyKind::Char, uSc, false, 1.0f};
}

Key Special(KeyKind eKind, std::uint16_t uSc, float fUnits, bool bExtended = false)
{
    return {eKind, uSc, bExtended, fUnits};
}

Row Chars(std::initializer_list<std::uint16_t> objCodes)
{
    Row vecRow;
    for (const std::uint16_t uC : objCodes) {
        vecRow.push_back(Char(uC));
    }
    return vecRow;
}

void Tap(std::vector<Stroke>& vecOut, const Key& objKey)
{
    vecOut.push_back({objKey.scancode, objKey.extended, true});
    vecOut.push_back({objKey.scancode, objKey.extended, false});
}

}

bool IsModifier(KeyKind eKind) noexcept
{
    return eKind == KeyKind::Shift || eKind == KeyKind::Ctrl || eKind == KeyKind::Alt;
}

std::vector<Row> BuildRows(bool bIso)
{
    std::vector<Row> vecRows;
    Row vecR0 = Chars({0x29, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D});
    vecR0.push_back(Special(KeyKind::Backspace, kUBackspaceScan, 2.0f));
    vecRows.push_back(std::move(vecR0));

    Row vecR1{Special(KeyKind::Tab, 0x0F, 1.5f)};
    for (const std::uint16_t uC : std::initializer_list<std::uint16_t>{0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B}) {
        vecR1.push_back(Char(uC));
    }
    if (!bIso) {
        vecR1.push_back({KeyKind::Char, 0x2B, false, 1.5f});
    } else {
        vecR1.push_back(Special(KeyKind::Enter, 0x1C, 1.5f));
    }
    vecRows.push_back(std::move(vecR1));

    Row vecR2{Special(KeyKind::Caps, 0x3A, 1.75f)};
    for (const std::uint16_t uC : std::initializer_list<std::uint16_t>{0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28}) {
        vecR2.push_back(Char(uC));
    }
    if (bIso) {
        vecR2.push_back(Char(0x2B));
        vecR2.push_back(Special(KeyKind::Enter, 0x1C, 1.25f));
    } else {
        vecR2.push_back(Special(KeyKind::Enter, 0x1C, 2.25f));
    }
    vecRows.push_back(std::move(vecR2));

    Row vecR3{Special(KeyKind::Shift, kUShiftScan, bIso ? 1.25f : 2.25f)};
    if (bIso) {
        vecR3.push_back(Char(0x56));
    }
    for (const std::uint16_t uC : std::initializer_list<std::uint16_t>{0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35}) {
        vecR3.push_back(Char(uC));
    }
    vecR3.push_back(Special(KeyKind::Up, 0x48, 1.0f, true));
    vecR3.push_back(Special(KeyKind::Shift, 0x36, 1.75f));
    vecRows.push_back(std::move(vecR3));

    vecRows.push_back({Special(KeyKind::Ctrl, kUCtrlScan, 1.5f), Special(KeyKind::Alt, kUAltScan, 1.5f), Special(KeyKind::Space, 0x39, 7.0f),
                    Special(KeyKind::Left, 0x4B, 1.0f, true), Special(KeyKind::Down, 0x50, 1.0f, true), Special(KeyKind::Right, 0x4D, 1.0f, true),
                    Special(KeyKind::Hide, 0, 2.0f)});
    return vecRows;
}

Config ParseConfig(std::string_view svText, std::string* pError)
{
    Config objConfig;
    const json::ParseResult objParsed = json::Parse(svText);
    const json::Object* pO = objParsed.value ? objParsed.value->AsObject() : nullptr;
    if (!pO) {
        if (pError) {
            *pError = objParsed.value ? "keyboard config must be a JSON object" : "invalid JSON: " + objParsed.error;
        }
        return objConfig;
    }
    if (const json::Value* pV = json::Find(*pO, "sounds"); pV && pV->AsBool()) {
        objConfig.sounds = *pV->AsBool();
    }
    if (const json::Value* pV = json::Find(*pO, "volume"); pV && pV->AsNumber()) {
        objConfig.volume = std::clamp(static_cast<float>(*pV->AsNumber()), 0.0f, 1.0f);
    }
    if (const json::Value* pV = json::Find(*pO, "sound_file"); pV && pV->AsString()) {
        objConfig.soundFile = *pV->AsString();
    }
    if (const json::Value* pV = json::Find(*pO, "layout"); pV && pV->AsString()) {
        objConfig.forceLayout = *pV->AsString();
    }
    if (const json::Value* pV = json::Find(*pO, "iso"); pV && pV->AsBool()) {
        objConfig.iso = *pV->AsBool();
    }
    if (const json::Value* pV = json::Find(*pO, "labels"); pV && pV->AsObject()) {
        for (const auto& [objKey, objValue] : *pV->AsObject()) {
            unsigned uCode = 0;
            const std::string_view svDigits = objKey.starts_with("0x") || objKey.starts_with("0X") ? std::string_view{objKey}.substr(2) : std::string_view{objKey};
            const int iBase = objKey.size() > 2 && (objKey[1] == 'x' || objKey[1] == 'X') ? 16 : 10;
            const auto [pchPtr, errEc] = std::from_chars(svDigits.data(), svDigits.data() + svDigits.size(), uCode, iBase);
            if (errEc == std::errc{} && pchPtr == svDigits.data() + svDigits.size() && objValue.AsString() && uCode < 0x200) {
                objConfig.labels[static_cast<std::uint16_t>(uCode)] = *objValue.AsString();
            } else if (pError) {
                *pError = "ignored label '" + objKey + "' (use a scancode like \"0x10\" and a string)";
            }
        }
    }
    return objConfig;
}

KeyboardState::KeyboardState(std::vector<Row> vecRows, LabelProvider fnLabels, std::map<std::uint16_t, std::string> mapOverrides)
    : m_vecRows(std::move(vecRows)), m_fnLabels(std::move(fnLabels)), m_mapOverrides(std::move(mapOverrides))
{
}

std::size_t KeyboardState::KeyCount() const noexcept
{
    std::size_t nN = 0;
    for (const Row& vecRow : m_vecRows) {
        nN += vecRow.size();
    }
    return nN;
}

const Key& KeyboardState::KeyAt(std::size_t nIndex) const
{
    for (const Row& vecRow : m_vecRows) {
        if (nIndex < vecRow.size()) {
            return vecRow[nIndex];
        }
        nIndex -= vecRow.size();
    }
    throw std::out_of_range("key index");
}

std::string KeyboardState::Label(std::size_t nIndex) const
{
    const Key& objKey = KeyAt(nIndex);
    switch (objKey.kind) {
    case KeyKind::Backspace:
        return "\xE2\x8C\xAB";
    case KeyKind::Tab:
        return "Tab";
    case KeyKind::Enter:
        return "Enter";
    case KeyKind::Shift:
        return m_bShiftLock ? "SHIFT" : (m_bShift ? "Shift \xE2\x80\xA2" : "Shift");
    case KeyKind::Ctrl:
        return m_bCtrl ? "Ctrl \xE2\x80\xA2" : "Ctrl";
    case KeyKind::Alt:
        return m_bAlt ? "Alt \xE2\x80\xA2" : "Alt";
    case KeyKind::Caps:
        return m_bCaps ? "Caps \xE2\x80\xA2" : "Caps";
    case KeyKind::Space:
        return " ";
    case KeyKind::Left:
        return "\xE2\x86\x90";
    case KeyKind::Right:
        return "\xE2\x86\x92";
    case KeyKind::Up:
        return "\xE2\x86\x91";
    case KeyKind::Down:
        return "\xE2\x86\x93";
    case KeyKind::Hide:
        return "Hide";
    case KeyKind::Char:
        break;
    }
    if (const auto itIt = m_mapOverrides.find(objKey.scancode); itIt != m_mapOverrides.end()) {
        return itIt->second;
    }
    return m_fnLabels ? m_fnLabels(objKey.scancode, m_bShift, m_bCaps) : std::string{};
}

std::vector<Stroke> KeyboardState::Press(std::size_t nIndex)
{
    const Key& objKey = KeyAt(nIndex);
    std::vector<Stroke> vecOut;
    switch (objKey.kind) {
    case KeyKind::Shift:
        if (m_bShiftLock) {
            m_bShiftLock = false;
            m_bShift = false;
        } else if (m_bShift) {
            m_bShiftLock = true;
        } else {
            m_bShift = true;
        }
        return vecOut;
    case KeyKind::Ctrl:
        m_bCtrl = !m_bCtrl;
        return vecOut;
    case KeyKind::Alt:
        m_bAlt = !m_bAlt;
        return vecOut;
    case KeyKind::Hide:
        m_bHide = true;
        return vecOut;
    case KeyKind::Caps:
        m_bCaps = !m_bCaps;
        Tap(vecOut, objKey);
        return vecOut;
    default:
        break;
    }
    const std::array<std::pair<bool, std::uint16_t>, 3> rgModifiers{{
        {m_bCtrl, kUCtrlScan}, {m_bAlt, kUAltScan}, {m_bShift, kUShiftScan},
    }};
    for (const auto& [bActive, uScancode] : rgModifiers) {
        if (bActive) {
            vecOut.push_back({uScancode, false, true});
        }
    }
    Tap(vecOut, objKey);
    for (auto itIt = rgModifiers.rbegin(); itIt != rgModifiers.rend(); ++itIt) {
        const auto& [bActive, uScancode] = *itIt;
        if (bActive) {
            vecOut.push_back({uScancode, false, false});
        }
    }
    m_bCtrl = false;
    m_bAlt = false;
    if (!m_bShiftLock) {
        m_bShift = false;
    }
    return vecOut;
}

std::vector<Stroke> KeyboardState::PressWordDelete() const
{
    return {{kUCtrlScan, false, true}, {kUBackspaceScan, false, true}, {kUBackspaceScan, false, false}, {kUCtrlScan, false, false}};
}

std::string KeyVariable(std::size_t nIndex)
{
    return std::format("k{}", nIndex);
}

std::string GenerateXrui(const KeyboardState& objState)
{
    std::string strOut =
        "@theme \"glass_dark\"\n\ncolumn {\n  id: keyboard\n  padding: 12\n  gap: 7\n  bg: $bg_panel\n  radius: $radius_panel\n  border: $border_width $border_color\n"
        "  row { height: 26; align: center; gap: 8\n"
        "    text { text: \"{layout_name}\"; font_size: 15; weight: bold; color: $text_muted }\n    spacer {}\n"
        "    text { id: preview; text: \"{typed}\"; font_size: 15; color: $text_primary }\n  }\n";
    std::size_t nIndex = 0;
    for (const Row& vecRow : objState.Rows()) {
        strOut += "  row {\n    gap: 7\n    height: fill\n";
        for (const Key& objKey : vecRow) {
            const bool bSpecial = objKey.kind != KeyKind::Char && objKey.kind != KeyKind::Space;
            const char* pchExtra = objKey.kind == KeyKind::Backspace ? "; on_long_press: word_delete" : "";
            const char* pchBg = objKey.kind == KeyKind::Enter ? "$accent; color: $text_on_accent; hover_bg: $bg_active" : (bSpecial ? "$bg_card" : "$bg_control");
            strOut += std::format("    button {{ id: key{0}; text: \"{{{1}}}\"; width: fill; grow: {2:.2f}; height: fill; padding: 0; radius: $radius_control; "
                               "font_size: {3}; bg: {4}; on_press: key_{0}{5} }}\n",
                               nIndex, KeyVariable(nIndex), objKey.units, bSpecial ? 17 : 24, pchBg, pchExtra);
            ++nIndex;
        }
        strOut += "  }\n";
    }
    strOut += "}\n";
    return strOut;
}

}
