#include "keyboard/keyboard_system_keyboard.hpp"

#include <array>
#include <cwctype>

namespace keyboard {

namespace {

std::string Narrow(std::wstring_view wsvText)
{
    if (wsvText.empty()) {
        return {};
    }
    const int iSize = WideCharToMultiByte(CP_UTF8, 0, wsvText.data(), static_cast<int>(wsvText.size()), nullptr, 0, nullptr, nullptr);
    std::string strOut(static_cast<std::size_t>(iSize), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wsvText.data(), static_cast<int>(wsvText.size()), strOut.data(), iSize, nullptr, nullptr);
    return strOut;
}

std::wstring Widen(std::string_view svText)
{
    if (svText.empty()) {
        return {};
    }
    const int iSize = MultiByteToWideChar(CP_UTF8, 0, svText.data(), static_cast<int>(svText.size()), nullptr, 0);
    std::wstring wstrOut(static_cast<std::size_t>(iSize), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, svText.data(), static_cast<int>(svText.size()), wstrOut.data(), iSize);
    return wstrOut;
}

}

HKL ActiveLayout()
{
    const HWND hForeground = GetForegroundWindow();
    const DWORD dwThread = hForeground ? GetWindowThreadProcessId(hForeground, nullptr) : 0;
    HKL hHkl = GetKeyboardLayout(dwThread);
    return hHkl ? hHkl : GetKeyboardLayout(0);
}

HKL ResolveLayout(const std::string& strSetting)
{
    if (strSetting.empty() || strSetting == "auto") {
        return ActiveLayout();
    }
    const HKL hLoaded = LoadKeyboardLayoutW(Widen(strSetting).c_str(), KLF_NOTELLSHELL);
    return hLoaded ? hLoaded : ActiveLayout();
}

bool DefaultIso(HKL hHkl)
{
    const LANGID uLang = LOWORD(reinterpret_cast<std::uintptr_t>(hHkl));
    switch (PRIMARYLANGID(uLang)) {
    case LANG_ENGLISH:
        return SUBLANGID(uLang) == SUBLANG_ENGLISH_UK || SUBLANGID(uLang) == SUBLANG_ENGLISH_EIRE;
    case LANG_KOREAN:
    case LANG_CHINESE:
    case LANG_JAPANESE:
    case LANG_THAI:
        return false;
    default:
        return true;
    }
}

LayoutInfo DescribeLayout(HKL hHkl)
{
    LayoutInfo objInfo;
    objInfo.hkl = hHkl;
    objInfo.iso = DefaultIso(hHkl);
    std::array<wchar_t, LOCALE_NAME_MAX_LENGTH> rgLocale{};
    const LCID ulLcid = MAKELCID(LOWORD(reinterpret_cast<std::uintptr_t>(hHkl)), SORT_DEFAULT);
    if (LCIDToLocaleName(ulLcid, rgLocale.data(), static_cast<int>(rgLocale.size()), 0) > 0) {
        std::array<wchar_t, 128> rgDisplay{};
        if (GetLocaleInfoEx(rgLocale.data(), LOCALE_SLOCALIZEDDISPLAYNAME, rgDisplay.data(), static_cast<int>(rgDisplay.size())) > 0) {
            objInfo.name = Narrow(rgDisplay.data());
        } else {
            objInfo.name = Narrow(rgLocale.data());
        }
    }
    if (objInfo.name.empty()) {
        objInfo.name = "Keyboard";
    }
    return objInfo;
}

std::string KeyLabel(HKL hHkl, std::uint16_t uScancode, bool bShift, bool bCaps)
{
    const UINT uVk = MapVirtualKeyExW(uScancode, MAPVK_VSC_TO_VK_EX, hHkl);
    if (uVk == 0) {
        return {};
    }
    std::array<BYTE, 256> rgState{};
    if (bShift) {
        rgState[VK_SHIFT] = 0x80;
    }
    if (bCaps) {
        rgState[VK_CAPITAL] = 0x01;
    }
    std::array<wchar_t, 8> rgBuffer{};
    constexpr UINT uKNoStateChange = 0x4;
    int iCount = ToUnicodeEx(uVk, uScancode, rgState.data(), rgBuffer.data(), static_cast<int>(rgBuffer.size()), uKNoStateChange, hHkl);
    if (iCount < 0) {
        iCount = 1;
    }
    if (iCount == 0 || (iCount == 1 && std::iswcntrl(rgBuffer[0]))) {
        return {};
    }
    return Narrow(std::wstring_view{rgBuffer.data(), static_cast<std::size_t>(iCount)});
}

LabelProvider LabelsFor(HKL hHkl)
{
    return [hHkl](std::uint16_t uScancode, bool bShift, bool bCaps) { return KeyLabel(hHkl, uScancode, bShift, bCaps); };
}

bool CapsLockOn()
{
    return (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
}

std::vector<INPUT> ToInputs(std::span<const Stroke> spStrokes)
{
    std::vector<INPUT> vecInputs;
    vecInputs.reserve(spStrokes.size());
    for (const Stroke& objS : spStrokes) {
        INPUT objIn{};
        objIn.type = INPUT_KEYBOARD;
        objIn.ki.wScan = objS.scancode;
        objIn.ki.dwFlags = KEYEVENTF_SCANCODE | (objS.extended ? KEYEVENTF_EXTENDEDKEY : 0u) | (objS.down ? 0u : KEYEVENTF_KEYUP);
        vecInputs.push_back(objIn);
    }
    return vecInputs;
}

unsigned Inject(std::span<const Stroke> spStrokes)
{
    std::vector<INPUT> vecInputs = ToInputs(spStrokes);
    if (vecInputs.empty()) {
        return 0;
    }
    return SendInput(static_cast<UINT>(vecInputs.size()), vecInputs.data(), sizeof(INPUT));
}

}
