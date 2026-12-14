#include "core/core_vr_panel.hpp"

#include "core/core_overlay_setup.hpp"

#include <algorithm>

namespace {

vr::HmdMatrix34_t ToHmd(const xr::Matrix34& matM) noexcept
{
    vr::HmdMatrix34_t matR{};
    for (std::size_t nRow = 0; nRow < 3; ++nRow) {
        for (std::size_t nCol = 0; nCol < 4; ++nCol) {
            matR.m[nRow][nCol] = matM[nRow][nCol];
        }
    }
    return matR;
}

xr::Matrix34 FromHmd(const vr::HmdMatrix34_t& matM) noexcept
{
    xr::Matrix34 matR{};
    for (std::size_t nRow = 0; nRow < 3; ++nRow) {
        for (std::size_t nCol = 0; nCol < 4; ++nCol) {
            matR[nRow][nCol] = matM.m[nRow][nCol];
        }
    }
    return matR;
}

}

xr::Matrix34 WristTransformFor(panels::Anchor eAnchor) noexcept
{
    const xr::WristPlacement& objP = xr::kWristPlacement;
    if (eAnchor == panels::Anchor::RightWrist) {
        return {{{0.0f, 0.0f, 1.0f, objP.outMeters}, {0.0f, -1.0f, 0.0f, objP.upMeters}, {1.0f, 0.0f, 0.0f, objP.backMeters}}};
    }
    return xr::WristTransform(objP);
}

VrPanel::VrPanel(const panels::PanelSpec& objSpec, xr::PointerSink* pSink)
    : m_strId(objSpec.id), m_pSink(pSink), m_uPixelWidth(objSpec.pixelWidth), m_uPixelHeight(objSpec.pixelHeight)
{
    m_objState = {objSpec.anchor, objSpec.pose, objSpec.widthMeters, objSpec.curvature, objSpec.visible};
    const std::string strKey = "xroverlay.panel." + objSpec.id;
    m_hHandle = xr::CreatePanelOverlay(*vr::VROverlay(), strKey.c_str(), objSpec.title.c_str(), m_objState.widthMeters, m_objState.curvature);
}

VrPanel::~VrPanel()
{
    if (m_hHandle != vr::k_ulOverlayHandleInvalid) {
        vr::VROverlay()->HideOverlay(m_hHandle);
        if (m_pTexture) {
            vr::VROverlay()->ClearOverlayTexture(m_hHandle);
        }
        vr::VROverlay()->DestroyOverlay(m_hHandle);
    }
}

float VrPanel::HeightMeters() const noexcept
{
    return xr::OverlayHeightMeters(m_objState.widthMeters, m_uPixelWidth, m_uPixelHeight);
}

void VrPanel::Submit(ID3D11Texture2D* pTexture, unsigned uPixelWidth, unsigned uPixelHeight)
{
    m_pTexture = pTexture;
    m_uPixelWidth = uPixelWidth;
    m_uPixelHeight = uPixelHeight;
    const vr::Texture_t objVrTexture{m_pTexture.Get(), vr::TextureType_DirectX, vr::ColorSpace_Auto};
    auto& objOverlay = *vr::VROverlay();
    xr::CheckOverlay(objOverlay, objOverlay.SetOverlayTexture(m_hHandle, &objVrTexture), "SetOverlayTexture(panel)");
    ApplyAlpha();
}

void VrPanel::ApplyState(const panels::PanelState& objState)
{
    const bool bCurvatureChanged = objState.curvature != m_objState.curvature;
    const bool bWidthChanged = objState.widthMeters != m_objState.widthMeters;
    m_objState = objState;
    if (bCurvatureChanged) {
        vr::VROverlay()->SetOverlayCurvature(m_hHandle, m_objState.curvature);
    }
    if (bWidthChanged) {
        vr::VROverlay()->SetOverlayWidthInMeters(m_hHandle, m_objState.widthMeters);
    }
    m_bPlacedOnce = false;
    ApplyAlpha();
}

void VrPanel::SetVisible(bool bVisible)
{
    m_objState.visible = bVisible;
    ApplyAlpha();
}

void VrPanel::SetAnchor(panels::Anchor eAnchor)
{
    m_objState.anchor = eAnchor;
    m_optAttached.reset();
    m_bPlacedOnce = false;
}

void VrPanel::SetCurvature(float fCurvature)
{
    m_objState.curvature = std::clamp(fCurvature, 0.0f, 0.5f);
    vr::VROverlay()->SetOverlayCurvature(m_hHandle, m_objState.curvature);
}

void VrPanel::SetWidth(float fWidthMeters)
{
    m_objState.widthMeters = std::clamp(fWidthMeters, xr::kMinPanelWidth, xr::kMaxPanelWidth);
    vr::VROverlay()->SetOverlayWidthInMeters(m_hHandle, m_objState.widthMeters);
}

void VrPanel::SetWorldPose(const xr::Matrix34& matWorld, const xr::Matrix34& matSpace)
{
    m_objState.anchor = panels::Anchor::World;
    m_objState.pose = xr::Compose(xr::InverseRigid(matSpace), matWorld);
    m_optAttached.reset();
    const vr::HmdMatrix34_t matTransform = ToHmd(matWorld);
    vr::VROverlay()->SetOverlayTransformAbsolute(m_hHandle, vr::TrackingUniverseStanding, &matTransform);
    m_bPlacedOnce = true;
}

void VrPanel::Place(std::optional<std::uint32_t> optLeftWrist, std::optional<std::uint32_t> optRightWrist, const xr::Matrix34& matSpace, bool bForce)
{
    std::optional<std::uint32_t> optDevice;
    if (m_objState.anchor == panels::Anchor::LeftWrist) {
        optDevice = optLeftWrist;
    } else if (m_objState.anchor == panels::Anchor::RightWrist) {
        optDevice = optRightWrist;
    }
    if (!bForce && m_bPlacedOnce && optDevice == m_optAttached) {
        return;
    }
    m_optAttached = optDevice;
    m_bPlacedOnce = true;
    if (optDevice) {
        const vr::HmdMatrix34_t matTransform = ToHmd(WristTransformFor(m_objState.anchor));
        vr::VROverlay()->SetOverlayTransformTrackedDeviceRelative(m_hHandle, *optDevice, &matTransform);
        return;
    }
    const xr::Matrix34 matPose = m_objState.anchor == panels::Anchor::World ? m_objState.pose : xr::StandingTransform(xr::kDefaultPlacement);
    const vr::HmdMatrix34_t matTransform = ToHmd(xr::Compose(matSpace, matPose));
    vr::VROverlay()->SetOverlayTransformAbsolute(m_hHandle, vr::TrackingUniverseStanding, &matTransform);
}

std::optional<xr::Matrix34> VrPanel::WorldPose(const std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount>& rgPoses,
                                               const xr::Matrix34& matSpace) const
{
    if (m_optAttached) {
        const vr::TrackedDevicePose_t& objPose = rgPoses[*m_optAttached];
        if (!objPose.bPoseIsValid) {
            return std::nullopt;
        }
        return xr::Compose(FromHmd(objPose.mDeviceToAbsoluteTracking), WristTransformFor(m_objState.anchor));
    }
    return xr::Compose(matSpace, m_objState.anchor == panels::Anchor::World ? m_objState.pose : xr::StandingTransform(xr::kDefaultPlacement));
}

void VrPanel::Fade(bool bShow, float fDtSeconds)
{
    m_fAlpha = xr::StepFade(m_fAlpha, bShow && m_objState.visible, fDtSeconds, xr::kFadeSeconds);
    ApplyAlpha();
}

void VrPanel::ApplyAlpha()
{
    const float fTarget = m_objState.visible ? m_fAlpha : 0.0f;
    if (fTarget != m_fAppliedAlpha) {
        vr::VROverlay()->SetOverlayAlpha(m_hHandle, fTarget);
        m_fAppliedAlpha = fTarget;
    }
    const bool bShow = m_pTexture && fTarget > 0.0f;
    if (bShow != m_bShown) {
        if (bShow) {
            vr::VROverlay()->ShowOverlay(m_hHandle);
        } else {
            vr::VROverlay()->HideOverlay(m_hHandle);
        }
        m_bShown = bShow;
    }
}
