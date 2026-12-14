#pragma once

#include "core/core_d3d_context.hpp"
#include "core/core_interaction.hpp"
#include "core/core_overlay_math.hpp"

#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <wrl/client.h>

#include <functional>

class PreviewWindow final {
public:
    struct Options {
        int clientWidth = 960;
        int clientHeight = 540;
        bool visible = true;
    };

    PreviewWindow(const D3DContext& objD3d, xr::PointerSink& objSink, const Options& objOptions);
    ~PreviewWindow();

    PreviewWindow(const PreviewWindow&) = delete;
    PreviewWindow& operator=(const PreviewWindow&) = delete;
    PreviewWindow(PreviewWindow&&) = delete;
    PreviewWindow& operator=(PreviewWindow&&) = delete;

    int Run(HANDLE hWakeHandle, DWORD dwTimeoutMs, const std::function<bool()>& fnOnIdle);
    void Close() noexcept;
    void Draw();
    void Present();

    [[nodiscard]] HWND Handle() const noexcept { return m_hHwnd; }
    [[nodiscard]] IDXGISwapChain1* SwapChain() const noexcept { return m_pSwapChain.Get(); }
    [[nodiscard]] xr::Rect OverlayRect() const noexcept;

private:
    static LRESULT CALLBACK WndProc(HWND hHwnd, UINT uMsg, WPARAM wpWParam, LPARAM lpLParam);
    LRESULT HandleMessage(UINT uMsg, WPARAM wpWParam, LPARAM lpLParam);

    void CreateWindowHandle(const Options& objOptions);
    void CreateSwapChain();
    void CreatePipeline();
    void CreateTargetView();
    void Resize(UINT uWidth, UINT uHeight);
    void ForwardPointer(UINT uMsg, LPARAM lpLParam);

    const D3DContext& m_objD3d;
    xr::PointerSink& m_objSink;
    bool m_bTrackingLeave = false;
    bool m_bLongPressArmed = false;
    POINT m_ptDownPoint{};
    bool m_bQuitOnDestroy = false;
    UINT m_uWidth = 0;
    UINT m_uHeight = 0;
    HWND m_hHwnd = nullptr;

    Microsoft::WRL::ComPtr<IDXGISwapChain1> m_pSwapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_pTargetView;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pPixelShader;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pOverlayView;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSampler;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstants;
};
