#pragma once

#include "core/core_interaction.hpp"

#include <windows.h>

namespace desktop {

[[nodiscard]] POINT UvToScreen(const RECT& rcMonitor, xr::Uv uvUv) noexcept;

class DesktopInput final : public xr::PointerSink {
public:
    explicit DesktopInput(const RECT& rcMonitor) : m_rcMonitor(rcMonitor) {}

    void SetMonitor(const RECT& rcMonitor) noexcept { m_rcMonitor = rcMonitor; }

    void PointerMove(xr::Uv uvUv) override;
    void PointerDown(xr::Uv uvUv) override;
    void PointerUp(xr::Uv uvUv) override;
    void PointerLeave() override;
    void PointerAltClick(xr::Uv uvUv, xr::AltButton eButton) override;
    void PointerLongPress(xr::Uv uvUv) override;
    void Scroll(float fNotches);

    [[nodiscard]] bool LeftDown() const noexcept { return m_bLeftDown; }

private:
    void Buttons(DWORD dwDown, DWORD dwUp);

    RECT m_rcMonitor;
    bool m_bLeftDown = false;
    float m_fScrollRemainder = 0.0f;
};

}
