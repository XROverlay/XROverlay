#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace keyboard {

enum class KeyKind {
    Char,
    Backspace,
    Tab,
    Enter,
    Shift,
    Ctrl,
    Alt,
    Caps,
    Space,
    Left,
    Right,
    Up,
    Down,
    Hide,
};

struct Key {
    KeyKind kind = KeyKind::Char;
    std::uint16_t scancode = 0;
    bool extended = false;
    float units = 1.0f;
};

using Row = std::vector<Key>;

struct Stroke {
    std::uint16_t scancode = 0;
    bool extended = false;
    bool down = true;

    friend bool operator==(const Stroke&, const Stroke&) = default;
};

using LabelProvider = std::function<std::string(std::uint16_t uScancode, bool bShift, bool bCaps)>;

[[nodiscard]] std::vector<Row> BuildRows(bool bIso);
[[nodiscard]] bool IsModifier(KeyKind eKind) noexcept;

struct Config {
    bool sounds = true;
    float volume = 0.6f;
    std::string soundFile;
    std::string forceLayout = "auto";
    std::optional<bool> iso;
    std::map<std::uint16_t, std::string> labels;
};

[[nodiscard]] Config ParseConfig(std::string_view svJson, std::string* pError = nullptr);

class KeyboardState final {
public:
    KeyboardState(std::vector<Row> vecRows, LabelProvider fnLabels, std::map<std::uint16_t, std::string> mapOverrides = {});

    [[nodiscard]] const std::vector<Row>& Rows() const noexcept { return m_vecRows; }
    [[nodiscard]] std::size_t KeyCount() const noexcept;
    [[nodiscard]] const Key& KeyAt(std::size_t nIndex) const;
    [[nodiscard]] std::string Label(std::size_t nIndex) const;

    [[nodiscard]] std::vector<Stroke> Press(std::size_t nIndex);
    [[nodiscard]] std::vector<Stroke> PressWordDelete() const;

    [[nodiscard]] bool Shift() const noexcept { return m_bShift; }
    [[nodiscard]] bool ShiftLocked() const noexcept { return m_bShiftLock; }
    [[nodiscard]] bool Ctrl() const noexcept { return m_bCtrl; }
    [[nodiscard]] bool Alt() const noexcept { return m_bAlt; }
    [[nodiscard]] bool Caps() const noexcept { return m_bCaps; }
    [[nodiscard]] bool HideRequested() noexcept { return std::exchange(m_bHide, false); }
    void SetCaps(bool bCaps) noexcept { m_bCaps = bCaps; }
    void SetLabelProvider(LabelProvider fnLabels) { m_fnLabels = std::move(fnLabels); }

private:
    std::vector<Row> m_vecRows;
    LabelProvider m_fnLabels;
    std::map<std::uint16_t, std::string> m_mapOverrides;
    bool m_bShift = false;
    bool m_bShiftLock = false;
    bool m_bCtrl = false;
    bool m_bAlt = false;
    bool m_bCaps = false;
    bool m_bHide = false;
};

[[nodiscard]] std::string GenerateXrui(const KeyboardState& objState);
[[nodiscard]] std::string KeyVariable(std::size_t nIndex);

}
