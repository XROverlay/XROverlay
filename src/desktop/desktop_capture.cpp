#include "desktop/desktop_capture.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>

#include <dxgi.h>
#include <inspectable.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>

namespace desktop {

namespace wgc = winrt::Windows::Graphics::Capture;
namespace wgd = winrt::Windows::Graphics::DirectX;

struct DesktopCapture::WinRt {
    wgd::Direct3D11::IDirect3DDevice m_objDevice{nullptr};
    wgc::GraphicsCaptureItem m_objItem{nullptr};
    wgc::Direct3D11CaptureFramePool m_objPool{nullptr};
    wgc::GraphicsCaptureSession m_objSession{nullptr};
    winrt::Windows::Graphics::SizeInt32 m_objSize{};
};

namespace {

BOOL CALLBACK CollectMonitor(HMONITOR hMonitor, HDC, LPRECT, LPARAM lpData)
{
    MONITORINFO objInfo{};
    objInfo.cbSize = sizeof(objInfo);
    if (GetMonitorInfoW(hMonitor, &objInfo)) {
        reinterpret_cast<std::vector<MonitorInfo>*>(lpData)->push_back({hMonitor, objInfo.rcMonitor, (objInfo.dwFlags & MONITORINFOF_PRIMARY) != 0});
    }
    return TRUE;
}

void Check(HRESULT hrHr, const char* pchWhat)
{
    if (FAILED(hrHr)) {
        throw std::runtime_error(std::format("{} failed (HRESULT 0x{:08X})", pchWhat, static_cast<unsigned long>(hrHr)));
    }
}

}

std::vector<MonitorInfo> EnumerateMonitors()
{
    std::vector<MonitorInfo> vecMonitors;
    EnumDisplayMonitors(nullptr, nullptr, CollectMonitor, reinterpret_cast<LPARAM>(&vecMonitors));
    std::stable_partition(vecMonitors.begin(), vecMonitors.end(), [](const MonitorInfo& objM) { return objM.primary; });
    return vecMonitors;
}

bool CaptureSupported() noexcept
{
    try {
        return wgc::GraphicsCaptureSession::IsSupported();
    } catch (...) {
        return false;
    }
}

DesktopCapture::DesktopCapture(ID3D11Device* pDevice, ID3D11DeviceContext* pContext, int iMonitorIndex)
    : m_pDevice(pDevice), m_pContext(pContext), m_pWinrt(std::make_unique<WinRt>())
{
    const std::vector<MonitorInfo> vecMonitors = EnumerateMonitors();
    if (vecMonitors.empty()) {
        throw std::runtime_error("no monitors found for desktop capture");
    }
    m_objMonitor = vecMonitors[static_cast<std::size_t>(std::clamp(iMonitorIndex, 0, static_cast<int>(vecMonitors.size()) - 1))];
    if (!CaptureSupported()) {
        throw std::runtime_error("Windows.Graphics.Capture is not supported on this system");
    }

    try {
        Microsoft::WRL::ComPtr<IDXGIDevice> pDxgi;
        Check(pDevice->QueryInterface(IID_PPV_ARGS(&pDxgi)), "QueryInterface(IDXGIDevice)");
        winrt::com_ptr<::IInspectable> pInspectable;
        Check(CreateDirect3D11DeviceFromDXGIDevice(pDxgi.Get(), pInspectable.put()), "CreateDirect3D11DeviceFromDXGIDevice");
        m_pWinrt->m_objDevice = pInspectable.as<wgd::Direct3D11::IDirect3DDevice>();

        const auto pInterop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        Check(pInterop->CreateForMonitor(m_objMonitor.handle, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(m_pWinrt->m_objItem)),
              "IGraphicsCaptureItemInterop::CreateForMonitor");
        m_pWinrt->m_objSize = m_pWinrt->m_objItem.Size();
        m_pWinrt->m_objPool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(m_pWinrt->m_objDevice, wgd::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2,
                                                                          m_pWinrt->m_objSize);
        m_pWinrt->m_objSession = m_pWinrt->m_objPool.CreateCaptureSession(m_pWinrt->m_objItem);
        try {
            if (winrt::Windows::Foundation::Metadata::ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession",
                                                                                        L"IsBorderRequired")) {
                m_pWinrt->m_objSession.IsBorderRequired(false);
            }
        } catch (const winrt::hresult_error&) {
        }
        m_pWinrt->m_objSession.StartCapture();
    } catch (const winrt::hresult_error& objE) {
        throw std::runtime_error("desktop capture failed: " + winrt::to_string(objE.message()));
    }
    EnsureTexture(static_cast<UINT>(m_pWinrt->m_objSize.Width), static_cast<UINT>(m_pWinrt->m_objSize.Height));
}

DesktopCapture::~DesktopCapture()
{
    try {
        if (m_pWinrt->m_objSession) {
            m_pWinrt->m_objSession.Close();
        }
        if (m_pWinrt->m_objPool) {
            m_pWinrt->m_objPool.Close();
        }
    } catch (...) {
    }
}

void DesktopCapture::EnsureTexture(UINT uWidth, UINT uHeight)
{
    if (m_pTexture && uWidth == m_uWidth && uHeight == m_uHeight) {
        return;
    }
    D3D11_TEXTURE2D_DESC objDesc{};
    objDesc.Width = std::max(1u, uWidth);
    objDesc.Height = std::max(1u, uHeight);
    objDesc.MipLevels = 1;
    objDesc.ArraySize = 1;
    objDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    objDesc.SampleDesc.Count = 1;
    objDesc.Usage = D3D11_USAGE_DEFAULT;
    objDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    m_pTexture.Reset();
    Check(m_pDevice->CreateTexture2D(&objDesc, nullptr, &m_pTexture), "CreateTexture2D(desktop)");
    m_uWidth = objDesc.Width;
    m_uHeight = objDesc.Height;
}

bool DesktopCapture::Poll()
{
    wgc::Direct3D11CaptureFrame objLatest{nullptr};
    try {
        for (auto objFrame = m_pWinrt->m_objPool.TryGetNextFrame(); objFrame; objFrame = m_pWinrt->m_objPool.TryGetNextFrame()) {
            objLatest = objFrame;
        }
    } catch (const winrt::hresult_error&) {
        return false;
    }
    if (!objLatest) {
        return false;
    }
    const auto objContentSize = objLatest.ContentSize();
    if (objContentSize.Width != m_pWinrt->m_objSize.Width || objContentSize.Height != m_pWinrt->m_objSize.Height) {
        m_pWinrt->m_objSize = objContentSize;
        m_pWinrt->m_objPool.Recreate(m_pWinrt->m_objDevice, wgd::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, objContentSize);
        EnsureTexture(static_cast<UINT>(objContentSize.Width), static_cast<UINT>(objContentSize.Height));
        return false;
    }
    const auto objAccess = objLatest.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pSource;
    if (FAILED(objAccess->GetInterface(IID_PPV_ARGS(&pSource)))) {
        return false;
    }
    D3D11_TEXTURE2D_DESC objDesc{};
    pSource->GetDesc(&objDesc);
    const D3D11_BOX objBox{0, 0, 0, std::min(objDesc.Width, m_uWidth), std::min(objDesc.Height, m_uHeight), 1};
    m_pContext->CopySubresourceRegion(m_pTexture.Get(), 0, 0, 0, 0, pSource.Get(), 0, &objBox);
    // Submit the copy while the capture frame is still held and before SteamVR consumes the texture.
    m_pContext->Flush();
    ++m_uFrames;
    return true;
}

}
