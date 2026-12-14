#pragma once

#include "keyboard/keyboard_model.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <windows.h>

namespace keyboard {

struct LayoutInfo {
    HKL hkl = nullptr;
    std::string name;
    bool iso = false;
};

[[nodiscard]] HKL ActiveLayout();
[[nodiscard]] HKL ResolveLayout(const std::string& strSetting);
[[nodiscard]] LayoutInfo DescribeLayout(HKL hHkl);
[[nodiscard]] bool DefaultIso(HKL hHkl);
[[nodiscard]] std::string KeyLabel(HKL hHkl, std::uint16_t uScancode, bool bShift, bool bCaps);
[[nodiscard]] LabelProvider LabelsFor(HKL hHkl);
[[nodiscard]] bool CapsLockOn();
[[nodiscard]] std::vector<INPUT> ToInputs(std::span<const Stroke> spStrokes);
unsigned Inject(std::span<const Stroke> spStrokes);

}
