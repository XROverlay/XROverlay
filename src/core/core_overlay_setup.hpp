#pragma once

#include <format>
#include <stdexcept>

#include <openvr.h>

namespace xr {

template <typename Overlay>
void CheckOverlay(Overlay& objOverlay, vr::EVROverlayError errError, const char* pchOperation)
{
    if (errError != vr::VROverlayError_None) {
        throw std::runtime_error(std::format("{} failed: {}", pchOperation, objOverlay.GetOverlayErrorNameFromEnum(errError)));
    }
}

template <typename Overlay, typename Configure>
vr::VROverlayHandle_t CreateConfiguredOverlay(Overlay& objOverlay, const char* pchKey, const char* pchTitle,
                                              const char* pchOperation, Configure objConfigure)
{
    vr::VROverlayHandle_t hHandle = vr::k_ulOverlayHandleInvalid;
    CheckOverlay(objOverlay, objOverlay.CreateOverlay(pchKey, pchTitle, &hHandle), pchOperation);
    try {
        objConfigure(hHandle);
    } catch (...) {
        objOverlay.DestroyOverlay(hHandle);
        throw;
    }
    return hHandle;
}

template <typename Overlay>
vr::VROverlayHandle_t CreatePanelOverlay(Overlay& objOverlay, const char* pchKey, const char* pchTitle, float fWidth, float fCurvature)
{
    return CreateConfiguredOverlay(objOverlay, pchKey, pchTitle, "CreateOverlay(panel)", [&](vr::VROverlayHandle_t hHandle) {
        CheckOverlay(objOverlay, objOverlay.SetOverlayFlag(hHandle, vr::VROverlayFlags_IsPremultiplied, true), "SetOverlayFlag(panel)");
        CheckOverlay(objOverlay, objOverlay.SetOverlayInputMethod(hHandle, vr::VROverlayInputMethod_None), "SetOverlayInputMethod(panel)");
        objOverlay.SetOverlayWidthInMeters(hHandle, fWidth);
        objOverlay.SetOverlayCurvature(hHandle, fCurvature);
        objOverlay.SetOverlayAlpha(hHandle, 0.0f);
    });
}

template <typename Overlay>
vr::VROverlayHandle_t CreateToastOverlay(Overlay& objOverlay)
{
    constexpr vr::HmdMatrix34_t matTransform{{
        {1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, -0.12f},
        {0.0f, 0.0f, 1.0f, -0.65f},
    }};
    return CreateConfiguredOverlay(objOverlay, "xroverlay.toast", "XROverlay notifications", "CreateOverlay(toast)", [&](vr::VROverlayHandle_t hHandle) {
        CheckOverlay(objOverlay, objOverlay.SetOverlayFlag(hHandle, vr::VROverlayFlags_IsPremultiplied, true), "SetOverlayFlag(toast)");
        CheckOverlay(objOverlay, objOverlay.SetOverlayWidthInMeters(hHandle, 0.34f), "SetOverlayWidthInMeters(toast)");
        CheckOverlay(objOverlay, objOverlay.SetOverlaySortOrder(hHandle, 2), "SetOverlaySortOrder(toast)");
        CheckOverlay(objOverlay, objOverlay.SetOverlayTransformTrackedDeviceRelative(hHandle, vr::k_unTrackedDeviceIndex_Hmd, &matTransform),
                     "SetOverlayTransformTrackedDeviceRelative(toast)");
    });
}

}
