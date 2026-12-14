#include "desktop/desktop_input.hpp"

#include <algorithm>
#include <cmath>

namespace desktop {

namespace {

void SendMouse(DWORD dwFlags, LONG lData = 0)
{
    INPUT objInput{};
    objInput.type = INPUT_MOUSE;
    objInput.mi.dwFlags = dwFlags;
    objInput.mi.mouseData = static_cast<DWORD>(lData);
    SendInput(1, &objInput, sizeof(INPUT));
}

}

POINT UvToScreen(const RECT& rcMonitor, xr::Uv uvUv) noexcept
{
    const float fU = std::clamp(uvUv.u, 0.0f, 1.0f);
    const float fV = std::clamp(uvUv.v, 0.0f, 1.0f);
    const LONG lWidth = rcMonitor.right - rcMonitor.left;
    const LONG lHeight = rcMonitor.bottom - rcMonitor.top;
    return {rcMonitor.left + std::min(lWidth - 1, static_cast<LONG>(fU * static_cast<float>(lWidth))),
            rcMonitor.top + std::min(lHeight - 1, static_cast<LONG>(fV * static_cast<float>(lHeight)))};
}

void DesktopInput::PointerMove(xr::Uv uvUv)
{
    const POINT ptP = UvToScreen(m_rcMonitor, uvUv);
    SetCursorPos(ptP.x, ptP.y);
}

void DesktopInput::PointerDown(xr::Uv uvUv)
{
    PointerMove(uvUv);
    SendMouse(MOUSEEVENTF_LEFTDOWN);
    m_bLeftDown = true;
}

void DesktopInput::PointerUp(xr::Uv uvUv)
{
    PointerMove(uvUv);
    PointerLeave();
}

void DesktopInput::PointerLeave()
{
    if (m_bLeftDown) {
        SendMouse(MOUSEEVENTF_LEFTUP);
        m_bLeftDown = false;
    }
}

void DesktopInput::Buttons(DWORD dwDown, DWORD dwUp)
{
    SendMouse(dwDown);
    SendMouse(dwUp);
}

void DesktopInput::PointerAltClick(xr::Uv uvUv, xr::AltButton eButton)
{
    PointerMove(uvUv);
    if (eButton == xr::AltButton::Right) {
        Buttons(MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_RIGHTUP);
    } else {
        Buttons(MOUSEEVENTF_MIDDLEDOWN, MOUSEEVENTF_MIDDLEUP);
    }
}

void DesktopInput::PointerLongPress(xr::Uv uvUv)
{
    PointerLeave();
    PointerAltClick(uvUv, xr::AltButton::Right);
}

void DesktopInput::Scroll(float fNotches)
{
    m_fScrollRemainder += fNotches * WHEEL_DELTA;
    const LONG lWhole = static_cast<LONG>(m_fScrollRemainder);
    if (lWhole != 0) {
        m_fScrollRemainder -= static_cast<float>(lWhole);
        SendMouse(MOUSEEVENTF_WHEEL, lWhole);
    }
}

}
