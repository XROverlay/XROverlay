#include "core/core_toast_overlay.hpp"

#include "core/core_overlay_setup.hpp"

ToastOverlay::ToastOverlay()
    : m_hHandle(xr::CreateToastOverlay(*vr::VROverlay()))
{
}

ToastOverlay::~ToastOverlay()
{
    if (m_hHandle != vr::k_ulOverlayHandleInvalid) {
        vr::VROverlay()->HideOverlay(m_hHandle);
        if (m_pTexture) {
            vr::VROverlay()->ClearOverlayTexture(m_hHandle);
        }
        vr::VROverlay()->DestroyOverlay(m_hHandle);
    }
}

void ToastOverlay::Submit(ID3D11Texture2D* pTexture)
{
    m_pTexture = pTexture;
    const vr::Texture_t objVrTexture{m_pTexture.Get(), vr::TextureType_DirectX, vr::ColorSpace_Auto};
    auto& objOverlay = *vr::VROverlay();
    xr::CheckOverlay(objOverlay, objOverlay.SetOverlayTexture(m_hHandle, &objVrTexture), "SetOverlayTexture(toast)");
}

void ToastOverlay::SetAlpha(float fAlpha)
{
    if (fAlpha == m_fAlpha) {
        return;
    }
    m_fAlpha = fAlpha;
    vr::VROverlay()->SetOverlayAlpha(m_hHandle, fAlpha);
    const bool bVisible = fAlpha > 0.0f && m_pTexture;
    if (bVisible != m_bVisible) {
        if (bVisible) {
            vr::VROverlay()->ShowOverlay(m_hHandle);
        } else {
            vr::VROverlay()->HideOverlay(m_hHandle);
        }
        m_bVisible = bVisible;
    }
}
