#pragma once

#include <memory>
#include <vector>

#include <d3d11.h>
#include <windows.h>
#include <wrl/client.h>

namespace desktop {

struct MonitorInfo {
    HMONITOR handle = nullptr;
    RECT bounds{};
    bool primary = false;
};

[[nodiscard]] std::vector<MonitorInfo> EnumerateMonitors();
[[nodiscard]] bool CaptureSupported() noexcept;

class DesktopCapture final {
public:
    DesktopCapture(ID3D11Device* pDevice, ID3D11DeviceContext* pContext, int iMonitorIndex);
    ~DesktopCapture();

    DesktopCapture(const DesktopCapture&) = delete;
    DesktopCapture& operator=(const DesktopCapture&) = delete;
    DesktopCapture(DesktopCapture&&) = delete;
    DesktopCapture& operator=(DesktopCapture&&) = delete;

    bool Poll();
    [[nodiscard]] ID3D11Texture2D* Texture() const noexcept { return m_pTexture.Get(); }
    [[nodiscard]] UINT Width() const noexcept { return m_uWidth; }
    [[nodiscard]] UINT Height() const noexcept { return m_uHeight; }
    [[nodiscard]] const RECT& MonitorBounds() const noexcept { return m_objMonitor.bounds; }
    [[nodiscard]] unsigned FrameCount() const noexcept { return m_uFrames; }

private:
    struct WinRt;

    void EnsureTexture(UINT uWidth, UINT uHeight);

    ID3D11Device* m_pDevice;
    ID3D11DeviceContext* m_pContext;
    MonitorInfo m_objMonitor;
    std::unique_ptr<WinRt> m_pWinrt;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pTexture;
    UINT m_uWidth = 0;
    UINT m_uHeight = 0;
    unsigned m_uFrames = 0;
};

}
