#include "preview/preview_window.hpp"

#include <d3dcompiler.h>
#include <windowsx.h>

#include <cstdio>
#include <cstdlib>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

using Microsoft::WRL::ComPtr;

namespace {

constexpr UINT_PTR kULongPressTimer = 1;
constexpr UINT kULongPressMs = 600;

constexpr wchar_t kRgClassName[] = L"XROverlayPreviewWindow";
constexpr float kFOverlayFill = 0.85f;
constexpr float kFCheckerSize = 16.0f;

constexpr std::string_view kSvShaderSource = R"(
cbuffer Params : register(b0)
{
    float4 overlayRect;
    float checkerSize;
    float3 padding;
};

Texture2D overlayTexture : register(t0);
SamplerState linearClamp : register(s0);

float4 VSMain(uint id : SV_VertexID) : SV_Position
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 PSMain(float4 position : SV_Position) : SV_Target
{
    uint2 cell = uint2(position.xy / checkerSize);
    float shade = ((cell.x + cell.y) & 1u) != 0u ? 0.16 : 0.10;
    float3 background = float3(shade, shade, shade);
    float2 uv = (position.xy - overlayRect.xy) / overlayRect.zw;
    float4 overlay = float4(0.0, 0.0, 0.0, 0.0);
    if (all(uv >= 0.0) && all(uv <= 1.0))
    {
        overlay = overlayTexture.SampleLevel(linearClamp, uv, 0.0);
    }
    return float4(overlay.rgb + background * (1.0 - overlay.a), 1.0);
}
)";

struct alignas(16) ShaderParams {
    float m_rgOverlayRect[4];
    float m_fCheckerSize;
    float m_rgPadding[3];
};

static_assert(sizeof(ShaderParams) == 32);

void ThrowIfFailed(HRESULT hrHr, std::string_view svWhat)
{
    if (FAILED(hrHr)) {
        throw std::runtime_error(std::format("{} failed (HRESULT 0x{:08X})", svWhat, static_cast<unsigned long>(hrHr)));
    }
}

ComPtr<ID3DBlob> CompileShader(const char* pchEntry, const char* pchTarget)
{
    ComPtr<ID3DBlob> pCode;
    ComPtr<ID3DBlob> pErrors;
    const HRESULT hrHr = D3DCompile(kSvShaderSource.data(), kSvShaderSource.size(), "PreviewShader", nullptr, nullptr, pchEntry, pchTarget,
                                  D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_WARNINGS_ARE_ERRORS, 0, &pCode, &pErrors);
    if (FAILED(hrHr)) {
        std::string strMessage = std::format("D3DCompile({}) failed", pchEntry);
        if (pErrors) {
            strMessage += ": ";
            strMessage.append(static_cast<const char*>(pErrors->GetBufferPointer()), pErrors->GetBufferSize());
        }
        throw std::runtime_error(strMessage);
    }
    return pCode;
}

void RegisterWindowClass(WNDPROC fnProc)
{
    static const bool bRegistered = [fnProc] {
        WNDCLASSEXW objWc{};
        objWc.cbSize = sizeof(objWc);
        objWc.style = CS_HREDRAW | CS_VREDRAW;
        objWc.lpfnWndProc = fnProc;
        objWc.hInstance = GetModuleHandleW(nullptr);
        objWc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        objWc.lpszClassName = kRgClassName;
        if (RegisterClassExW(&objWc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            throw std::runtime_error("RegisterClassExW failed");
        }
        return true;
    }();
    (void)bRegistered;
}

}

PreviewWindow::PreviewWindow(const D3DContext& objD3d, xr::PointerSink& objSink, const Options& objOptions)
    : m_objD3d(objD3d), m_objSink(objSink)
{
    CreateWindowHandle(objOptions);
    try {
        CreateSwapChain();
        CreatePipeline();
    } catch (...) {
        DestroyWindow(m_hHwnd);
        throw;
    }
    if (objOptions.visible) {
        ShowWindow(m_hHwnd, SW_SHOWNORMAL);
        UpdateWindow(m_hHwnd);
    }
}

PreviewWindow::~PreviewWindow()
{
    m_objD3d.Context()->OMSetRenderTargets(0, nullptr, nullptr);
    m_pTargetView.Reset();
    m_pSwapChain.Reset();
    if (m_hHwnd) {
        DestroyWindow(m_hHwnd);
    }
}

void PreviewWindow::CreateWindowHandle(const Options& objOptions)
{
    RegisterWindowClass(&PreviewWindow::WndProc);

    constexpr DWORD dwStyle = WS_OVERLAPPEDWINDOW;
    RECT rcRect{0, 0, objOptions.clientWidth, objOptions.clientHeight};
    AdjustWindowRectEx(&rcRect, dwStyle, FALSE, 0);

    m_hHwnd = CreateWindowExW(0, kRgClassName, L"XROverlay Preview", dwStyle, CW_USEDEFAULT, CW_USEDEFAULT, rcRect.right - rcRect.left,
                            rcRect.bottom - rcRect.top, nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hHwnd) {
        throw std::runtime_error("CreateWindowExW failed");
    }

    RECT rcClient{};
    GetClientRect(m_hHwnd, &rcClient);
    m_uWidth = static_cast<UINT>(rcClient.right - rcClient.left > 0 ? rcClient.right - rcClient.left : 1);
    m_uHeight = static_cast<UINT>(rcClient.bottom - rcClient.top > 0 ? rcClient.bottom - rcClient.top : 1);
}

void PreviewWindow::CreateSwapChain()
{
    ComPtr<IDXGIDevice> pDxgiDevice;
    ThrowIfFailed(m_objD3d.Device()->QueryInterface(IID_PPV_ARGS(&pDxgiDevice)), "QueryInterface(IDXGIDevice)");
    ComPtr<IDXGIAdapter> pAdapter;
    ThrowIfFailed(pDxgiDevice->GetAdapter(&pAdapter), "IDXGIDevice::GetAdapter");
    ComPtr<IDXGIFactory2> pFactory;
    ThrowIfFailed(pAdapter->GetParent(IID_PPV_ARGS(&pFactory)), "IDXGIAdapter::GetParent");

    DXGI_SWAP_CHAIN_DESC1 objDesc{};
    objDesc.Width = m_uWidth;
    objDesc.Height = m_uHeight;
    objDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    objDesc.SampleDesc.Count = 1;
    objDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    objDesc.BufferCount = 2;
    objDesc.Scaling = DXGI_SCALING_STRETCH;
    objDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    objDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    ThrowIfFailed(pFactory->CreateSwapChainForHwnd(m_objD3d.Device(), m_hHwnd, &objDesc, nullptr, nullptr, &m_pSwapChain),
                  "CreateSwapChainForHwnd");
    pFactory->MakeWindowAssociation(m_hHwnd, DXGI_MWA_NO_ALT_ENTER);
    CreateTargetView();
}

void PreviewWindow::CreatePipeline()
{
    ID3D11Device* pDevice = m_objD3d.Device();

    const ComPtr<ID3DBlob> pVs = CompileShader("VSMain", "vs_4_0");
    const ComPtr<ID3DBlob> pPs = CompileShader("PSMain", "ps_4_0");
    ThrowIfFailed(pDevice->CreateVertexShader(pVs->GetBufferPointer(), pVs->GetBufferSize(), nullptr, &m_pVertexShader), "CreateVertexShader");
    ThrowIfFailed(pDevice->CreatePixelShader(pPs->GetBufferPointer(), pPs->GetBufferSize(), nullptr, &m_pPixelShader), "CreatePixelShader");

    ThrowIfFailed(pDevice->CreateShaderResourceView(m_objD3d.Texture(), nullptr, &m_pOverlayView), "CreateShaderResourceView");

    D3D11_SAMPLER_DESC objSampler{};
    objSampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    objSampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    objSampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    objSampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    objSampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    objSampler.MaxLOD = D3D11_FLOAT32_MAX;
    ThrowIfFailed(pDevice->CreateSamplerState(&objSampler, &m_pSampler), "CreateSamplerState");

    D3D11_BUFFER_DESC objCb{};
    objCb.ByteWidth = sizeof(ShaderParams);
    objCb.Usage = D3D11_USAGE_DEFAULT;
    objCb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ThrowIfFailed(pDevice->CreateBuffer(&objCb, nullptr, &m_pConstants), "CreateBuffer(constants)");
}

void PreviewWindow::CreateTargetView()
{
    ComPtr<ID3D11Texture2D> pBackBuffer;
    ThrowIfFailed(m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer)), "IDXGISwapChain1::GetBuffer");
    ThrowIfFailed(m_objD3d.Device()->CreateRenderTargetView(pBackBuffer.Get(), nullptr, &m_pTargetView), "CreateRenderTargetView");
}

void PreviewWindow::Resize(UINT uWidth, UINT uHeight)
{
    if (uWidth == 0 || uHeight == 0 || (uWidth == m_uWidth && uHeight == m_uHeight) || !m_pSwapChain) {
        return;
    }
    m_uWidth = uWidth;
    m_uHeight = uHeight;
    m_objD3d.Context()->OMSetRenderTargets(0, nullptr, nullptr);
    m_pTargetView.Reset();
    m_objD3d.Context()->Flush();
    ThrowIfFailed(m_pSwapChain->ResizeBuffers(0, m_uWidth, m_uHeight, DXGI_FORMAT_UNKNOWN, 0), "ResizeBuffers");
    CreateTargetView();
}

xr::Rect PreviewWindow::OverlayRect() const noexcept
{
    return xr::FitRect(static_cast<float>(m_uWidth), static_cast<float>(m_uHeight), static_cast<float>(D3DContext::Width),
                       static_cast<float>(D3DContext::Height), kFOverlayFill);
}

void PreviewWindow::Draw()
{
    ID3D11DeviceContext* pCtx = m_objD3d.Context();
    const xr::Rect rcRect = OverlayRect();

    const ShaderParams objParams{{rcRect.x, rcRect.y, rcRect.width, rcRect.height}, kFCheckerSize, {0.0f, 0.0f, 0.0f}};
    pCtx->UpdateSubresource(m_pConstants.Get(), 0, nullptr, &objParams, 0, 0);

    const D3D11_VIEWPORT objViewport{0.0f, 0.0f, static_cast<float>(m_uWidth), static_cast<float>(m_uHeight), 0.0f, 1.0f};
    ID3D11RenderTargetView* rgTargets[] = {m_pTargetView.Get()};
    ID3D11ShaderResourceView* rgViews[] = {m_pOverlayView.Get()};
    ID3D11SamplerState* rgSamplers[] = {m_pSampler.Get()};
    ID3D11Buffer* rgBuffers[] = {m_pConstants.Get()};

    pCtx->OMSetRenderTargets(1, rgTargets, nullptr);
    pCtx->RSSetViewports(1, &objViewport);
    pCtx->IASetInputLayout(nullptr);
    pCtx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    pCtx->VSSetShader(m_pVertexShader.Get(), nullptr, 0);
    pCtx->PSSetShader(m_pPixelShader.Get(), nullptr, 0);
    pCtx->PSSetShaderResources(0, 1, rgViews);
    pCtx->PSSetSamplers(0, 1, rgSamplers);
    pCtx->PSSetConstantBuffers(0, 1, rgBuffers);
    pCtx->Draw(3, 0);

    ID3D11ShaderResourceView* rgNullViews[] = {nullptr};
    pCtx->PSSetShaderResources(0, 1, rgNullViews);
}

void PreviewWindow::Present()
{
    const HRESULT hrHr = m_pSwapChain->Present(1, 0);
    if (hrHr != DXGI_STATUS_OCCLUDED) {
        ThrowIfFailed(hrHr, "IDXGISwapChain1::Present");
    }
}

int PreviewWindow::Run(HANDLE hWakeHandle, DWORD dwTimeoutMs, const std::function<bool()>& fnOnIdle)
{
    m_bQuitOnDestroy = true;
    if (m_hHwnd && !IsWindowVisible(m_hHwnd)) {
        ShowWindow(m_hHwnd, SW_SHOWNORMAL);
    }
    MSG objMsg{};
    for (;;) {
        while (PeekMessageW(&objMsg, nullptr, 0, 0, PM_REMOVE)) {
            if (objMsg.message == WM_QUIT) {
                return static_cast<int>(objMsg.wParam);
            }
            TranslateMessage(&objMsg);
            DispatchMessageW(&objMsg);
        }
        if (fnOnIdle && fnOnIdle() && m_hHwnd) {
            InvalidateRect(m_hHwnd, nullptr, FALSE);
            continue;
        }
        const DWORD dwHandleCount = hWakeHandle ? 1u : 0u;
        MsgWaitForMultipleObjectsEx(dwHandleCount, hWakeHandle ? &hWakeHandle : nullptr, dwTimeoutMs, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}

void PreviewWindow::Close() noexcept
{
    if (m_hHwnd) {
        DestroyWindow(m_hHwnd);
    }
}

void PreviewWindow::ForwardPointer(UINT uMsg, LPARAM lpLParam)
{
    const xr::Uv uvUv = xr::ClientToUv(OverlayRect(), static_cast<float>(GET_X_LPARAM(lpLParam)), static_cast<float>(GET_Y_LPARAM(lpLParam)));
    switch (uMsg) {
    case WM_MOUSEMOVE:
        m_objSink.PointerMove(uvUv);
        break;
    case WM_LBUTTONDOWN:
        m_objSink.PointerDown(uvUv);
        break;
    case WM_RBUTTONUP:
        m_objSink.PointerAltClick(uvUv, xr::AltButton::Right);
        break;
    case WM_MBUTTONUP:
        m_objSink.PointerAltClick(uvUv, xr::AltButton::Middle);
        break;
    case WM_LBUTTONUP:
        m_objSink.PointerUp(uvUv);
        break;
    default:
        break;
    }
}

LRESULT CALLBACK PreviewWindow::WndProc(HWND hHwnd, UINT uMsg, WPARAM wpWParam, LPARAM lpLParam)
{
    if (uMsg == WM_NCCREATE) {
        const auto* pCreate = reinterpret_cast<const CREATESTRUCTW*>(lpLParam);
        auto* pSelf = static_cast<PreviewWindow*>(pCreate->lpCreateParams);
        pSelf->m_hHwnd = hHwnd;
        SetWindowLongPtrW(hHwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pSelf));
    }
    auto* pSelf = reinterpret_cast<PreviewWindow*>(GetWindowLongPtrW(hHwnd, GWLP_USERDATA));
    if (!pSelf) {
        return DefWindowProcW(hHwnd, uMsg, wpWParam, lpLParam);
    }
    try {
        return pSelf->HandleMessage(uMsg, wpWParam, lpLParam);
    } catch (const std::exception& objE) {
        std::fprintf(stderr, "XROverlay preview: %s\n", objE.what());
        DestroyWindow(hHwnd);
        return 0;
    }
}

LRESULT PreviewWindow::HandleMessage(UINT uMsg, WPARAM wpWParam, LPARAM lpLParam)
{
    switch (uMsg) {
    case WM_SIZE:
        Resize(LOWORD(lpLParam), HIWORD(lpLParam));
        InvalidateRect(m_hHwnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT objPs{};
        BeginPaint(m_hHwnd, &objPs);
        Draw();
        Present();
        EndPaint(m_hHwnd, &objPs);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (!m_bTrackingLeave) {
            TRACKMOUSEEVENT objTme{sizeof(objTme), TME_LEAVE, m_hHwnd, 0};
            m_bTrackingLeave = TrackMouseEvent(&objTme) != FALSE;
        }
        if (m_bLongPressArmed && (std::abs(GET_X_LPARAM(lpLParam) - m_ptDownPoint.x) > 6 || std::abs(GET_Y_LPARAM(lpLParam) - m_ptDownPoint.y) > 6)) {
            KillTimer(m_hHwnd, kULongPressTimer);
            m_bLongPressArmed = false;
        }
        ForwardPointer(uMsg, lpLParam);
        return 0;
    case WM_LBUTTONDOWN:
        SetCapture(m_hHwnd);
        m_ptDownPoint = {GET_X_LPARAM(lpLParam), GET_Y_LPARAM(lpLParam)};
        m_bLongPressArmed = SetTimer(m_hHwnd, kULongPressTimer, kULongPressMs, nullptr) != 0;
        ForwardPointer(uMsg, lpLParam);
        return 0;
    case WM_TIMER:
        if (wpWParam == kULongPressTimer) {
            KillTimer(m_hHwnd, kULongPressTimer);
            if (m_bLongPressArmed) {
                m_bLongPressArmed = false;
                m_objSink.PointerLongPress(xr::ClientToUv(OverlayRect(), static_cast<float>(m_ptDownPoint.x), static_cast<float>(m_ptDownPoint.y)));
            }
            return 0;
        }
        break;
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        ForwardPointer(uMsg, lpLParam);
        return 0;
    case WM_LBUTTONUP:
        if (m_bLongPressArmed) {
            KillTimer(m_hHwnd, kULongPressTimer);
            m_bLongPressArmed = false;
        }
        if (GetCapture() == m_hHwnd) {
            ReleaseCapture();
        }
        ForwardPointer(uMsg, lpLParam);
        return 0;
    case WM_MOUSELEAVE: {
        m_bTrackingLeave = false;
        if (GetCapture() == m_hHwnd) {
            return 0;
        }
        m_objSink.PointerLeave();
        return 0;
    }
    case WM_KEYDOWN:
        if (wpWParam == VK_ESCAPE) {
            DestroyWindow(m_hHwnd);
        }
        return 0;
    case WM_NCDESTROY: {
        const HWND hHwnd = m_hHwnd;
        SetWindowLongPtrW(hHwnd, GWLP_USERDATA, 0);
        m_hHwnd = nullptr;
        if (m_bQuitOnDestroy) {
            PostQuitMessage(0);
        }
        return DefWindowProcW(hHwnd, uMsg, wpWParam, lpLParam);
    }
    default:
        break;
    }
    return DefWindowProcW(m_hHwnd, uMsg, wpWParam, lpLParam);
}
