#include "keyboard/keyboard_controller.hpp"

#include <array>
#include <charconv>
#include <utility>

namespace keyboard {

namespace {

constexpr std::size_t kNTypedLimit = 40;

void PopCodepoint(std::string& strText)
{
    while (!strText.empty()) {
        const auto byC = static_cast<unsigned char>(strText.back());
        strText.pop_back();
        if ((byC & 0xC0) != 0x80) {
            return;
        }
    }
}

void TrimFront(std::string& strText)
{
    while (strText.size() > kNTypedLimit) {
        std::size_t nCut = 1;
        while (nCut < strText.size() && (static_cast<unsigned char>(strText[nCut]) & 0xC0) == 0x80) {
            ++nCut;
        }
        strText.erase(0, nCut);
    }
}

}

KeyboardController::KeyboardController(bool bIso, LabelProvider fnLabels, std::map<std::uint16_t, std::string> mapOverrides, Injector fnInject, Clicker fnClick)
    : m_objState(BuildRows(bIso), std::move(fnLabels), std::move(mapOverrides)), m_fnInject(std::move(fnInject)), m_fnClick(std::move(fnClick))
{
}

void KeyboardController::Publish(ui::UiDocument& objDocument) const
{
    const std::size_t nCount = m_objState.KeyCount();
    for (std::size_t nIndex = 0; nIndex < nCount; ++nIndex) {
        objDocument.SetVariable(KeyVariable(nIndex), m_objState.Label(nIndex));
    }
    objDocument.SetVariable("typed", m_strTyped);
    objDocument.SetVariable("layout_name", m_strLayoutName);
}

void KeyboardController::SetLayout(LabelProvider fnLabels, std::string strName)
{
    m_objState.SetLabelProvider(std::move(fnLabels));
    m_strLayoutName = std::move(strName);
}

void KeyboardController::SyncCaps(bool bCaps)
{
    m_objState.SetCaps(bCaps);
}

void KeyboardController::Record(std::size_t nIndex)
{
    const Key& objKey = m_objState.KeyAt(nIndex);
    switch (objKey.kind) {
    case KeyKind::Char:
        if (!m_objState.Ctrl() && !m_objState.Alt()) {
            m_strTyped += m_objState.Label(nIndex);
        }
        break;
    case KeyKind::Space:
        m_strTyped += ' ';
        break;
    case KeyKind::Backspace:
        PopCodepoint(m_strTyped);
        break;
    case KeyKind::Enter:
        m_strTyped.clear();
        break;
    default:
        break;
    }
    TrimFront(m_strTyped);
}

bool KeyboardController::Handle(const ui::ActionEvent& objEvent)
{
    constexpr std::string_view svKeyPrefix = "key_";
    std::string_view svAction = objEvent.action;
    if (svAction == "word_delete") {
        const std::vector<Stroke> vecStrokes = m_objState.PressWordDelete();
        if (m_fnInject) {
            m_fnInject(vecStrokes);
        }
        while (!m_strTyped.empty() && m_strTyped.back() == ' ') {
            m_strTyped.pop_back();
        }
        while (!m_strTyped.empty() && m_strTyped.back() != ' ') {
            PopCodepoint(m_strTyped);
        }
        if (m_fnClick) {
            m_fnClick();
        }
        return true;
    }
    if (!svAction.starts_with(svKeyPrefix)) {
        return false;
    }
    svAction.remove_prefix(svKeyPrefix.size());
    std::size_t nIndex = 0;
    const char* pchEnd = svAction.data() + svAction.size();
    const auto [pchPtr, errEc] = std::from_chars(svAction.data(), pchEnd, nIndex);
    if (errEc != std::errc{} || pchPtr != pchEnd || nIndex >= m_objState.KeyCount()) {
        return false;
    }
    Record(nIndex);
    const std::vector<Stroke> vecStrokes = m_objState.Press(nIndex);
    if (m_fnInject && !vecStrokes.empty()) {
        m_fnInject(vecStrokes);
    }
    if (m_fnClick) {
        m_fnClick();
    }
    return true;
}

bool KeyboardController::HandleAndPublish(const ui::ActionEvent& objEvent, ui::UiDocument& objDocument)
{
    const auto fnModifiers = [this] {
        return std::array{m_objState.Shift(), m_objState.ShiftLocked(), m_objState.Ctrl(), m_objState.Alt(), m_objState.Caps()};
    };
    const auto rgBefore = fnModifiers();
    if (!Handle(objEvent)) {
        return false;
    }
    if (fnModifiers() != rgBefore) {
        Publish(objDocument);
    } else {
        objDocument.SetVariable("typed", m_strTyped);
    }
    return true;
}

}
