#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include <openvr.h>

class ToastOverlay final {
public:
    static constexpr UINT kWidth = 512;
    static constexpr UINT kHeight = 128;

    ToastOverlay();
    ~ToastOverlay();

    ToastOverlay(const ToastOverlay&) = delete;
    ToastOverlay& operator=(const ToastOverlay&) = delete;
    ToastOverlay(ToastOverlay&&) = delete;
    ToastOverlay& operator=(ToastOverlay&&) = delete;

    void Submit(ID3D11Texture2D* pTexture);
    void SetAlpha(float fAlpha);

private:
    vr::VROverlayHandle_t m_hHandle = vr::k_ulOverlayHandleInvalid;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pTexture;
    float m_fAlpha = -1.0f;
    bool m_bVisible = false;
};
