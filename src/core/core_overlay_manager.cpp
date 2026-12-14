#include "core/core_overlay_manager.hpp"

#include "core/core_cursor_texture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

constexpr char kRgCursorKey[] = "xroverlay.cursor";
constexpr float kFCursorWidthMeters = 0.012f;
constexpr float kFCursorLiftMeters = 0.003f;
constexpr float kFMaxPointerDistanceMeters = 8.0f;
constexpr float kFStickDeadzone = 0.25f;
constexpr float kFPushSpeed = 1.5f;
constexpr float kFScaleSpeed = 1.2f;
constexpr float kFScrollSpeed = 6.0f;
constexpr float kFEyeHeight = 1.6f;
constexpr std::array<xr::Hand, 2> kRgHands{xr::Hand::Left, xr::Hand::Right};

static_assert(xr::kOpenVrRoleLeftHand == vr::TrackedControllerRole_LeftHand);
static_assert(xr::kOpenVrRoleRightHand == vr::TrackedControllerRole_RightHand);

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

std::string StringProperty(vr::TrackedDeviceIndex_t uIndex, vr::ETrackedDeviceProperty eProp)
{
    std::array<char, vr::k_unMaxPropertyStringSize> rgBuffer{};
    vr::ETrackedPropertyError errError = vr::TrackedProp_Success;
    const std::uint32_t uLength =
        vr::VRSystem()->GetStringTrackedDeviceProperty(uIndex, eProp, rgBuffer.data(), static_cast<std::uint32_t>(rgBuffer.size()), &errError);
    return errError != vr::TrackedProp_Success || uLength == 0 ? std::string{} : std::string{rgBuffer.data()};
}

xr::TrackingState ToTrackingState(const vr::TrackedDevicePose_t& objPose) noexcept
{
    if (!objPose.bDeviceIsConnected) {
        return xr::TrackingState::NotConnected;
    }
    switch (objPose.eTrackingResult) {
    case vr::TrackingResult_Running_OK:
        return xr::TrackingState::Ok;
    case vr::TrackingResult_Running_OutOfRange:
    case vr::TrackingResult_Calibrating_OutOfRange:
        return xr::TrackingState::OutOfRange;
    case vr::TrackingResult_Calibrating_InProgress:
        return xr::TrackingState::Calibrating;
    case vr::TrackingResult_Fallback_RotationOnly:
        return xr::TrackingState::RotationOnly;
    default:
        return xr::TrackingState::Uninitialized;
    }
}

void Log(const std::string& strLine)
{
    std::printf("[openvr] %s\n", strLine.c_str());
    std::fflush(stdout);
}

float PredictedSecondsToPhotons() noexcept
{
    float fSeconds = vr::VRCompositor() ? vr::VRCompositor()->GetFrameTimeRemaining() : 0.0f;
    vr::ETrackedPropertyError errError = vr::TrackedProp_Success;
    const float fVsyncToPhotons =
        vr::VRSystem()->GetFloatTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd, vr::Prop_SecondsFromVsyncToPhotons_Float, &errError);
    if (errError == vr::TrackedProp_Success) {
        fSeconds += fVsyncToPhotons;
    }
    return std::clamp(fSeconds, 0.0f, 0.05f);
}

vr::ETrackedControllerRole ToRole(xr::Hand eHand) noexcept
{
    return eHand == xr::Hand::Left ? vr::TrackedControllerRole_LeftHand : vr::TrackedControllerRole_RightHand;
}

float Deadzone(float fV) noexcept
{
    return std::abs(fV) < kFStickDeadzone ? 0.0f : (fV - std::copysign(kFStickDeadzone, fV)) / (1.0f - kFStickDeadzone);
}

}

OverlayManager::OverlayManager(const std::filesystem::path& objActionManifest)
{
    vr::EVRInitError errInitError = vr::VRInitError_None;
    vr::VR_Init(&errInitError, vr::VRApplication_Overlay);
    if (errInitError != vr::VRInitError_None) {
        throw std::runtime_error(std::format("VR_Init failed: {}", vr::VR_GetVRInitErrorAsEnglishDescription(errInitError)));
    }
    try {
        if (!vr::VROverlay() || !vr::VRSystem()) {
            throw std::runtime_error("IVROverlay or IVRSystem interface unavailable");
        }
        InitInput(objActionManifest);
        if (vr::VROverlay()->CreateOverlay(kRgCursorKey, "XROverlay cursor", &m_hCursor) != vr::VROverlayError_None) {
            throw std::runtime_error("CreateOverlay(cursor) failed");
        }
        vr::VROverlay()->SetOverlayFlag(m_hCursor, vr::VROverlayFlags_IsPremultiplied, true);
        vr::VROverlay()->SetOverlayWidthInMeters(m_hCursor, kFCursorWidthMeters);
        vr::VROverlay()->SetOverlaySortOrder(m_hCursor, 10);
        RefreshDevices();
    } catch (...) {
        if (m_hCursor != vr::k_ulOverlayHandleInvalid) {
            vr::VROverlay()->DestroyOverlay(m_hCursor);
        }
        vr::VR_Shutdown();
        throw;
    }
}

OverlayManager::~OverlayManager()
{
    m_pLaser.reset();
    if (m_hCursor != vr::k_ulOverlayHandleInvalid) {
        vr::VROverlay()->HideOverlay(m_hCursor);
        if (m_pCursorTexture) {
            vr::VROverlay()->ClearOverlayTexture(m_hCursor);
        }
        vr::VROverlay()->DestroyOverlay(m_hCursor);
    }
    m_pCursorTexture.Reset();
    vr::VR_Shutdown();
}

std::int32_t OverlayManager::AdapterIndex() const noexcept
{
    std::int32_t iIndex = -1;
    vr::VRSystem()->GetDXGIOutputInfo(&iIndex);
    return iIndex;
}

void OverlayManager::InitInput(const std::filesystem::path& objActionManifest)
{
    vr::IVRInput* pInput = vr::VRInput();
    std::error_code objEc;
    if (!pInput || objActionManifest.empty() || !std::filesystem::exists(objActionManifest, objEc)) {
        Log("SteamVR Input manifest not found: using legacy controller input");
        return;
    }
    const std::string strManifest = std::filesystem::absolute(objActionManifest, objEc).string();
    if (const vr::EVRInputError errError = pInput->SetActionManifestPath(strManifest.c_str()); errError != vr::VRInputError_None) {
        Log(std::format("SetActionManifestPath failed ({}): using legacy controller input", static_cast<int>(errError)));
        return;
    }
    const auto fnAction = [&](const char* pchName, vr::VRActionHandle_t& hHandle) { return pInput->GetActionHandle(pchName, &hHandle) == vr::VRInputError_None; };
    const bool bOk = pInput->GetActionSetHandle("/actions/xroverlay", &m_hActionSet) == vr::VRInputError_None &&
                    fnAction("/actions/xroverlay/in/click", m_hClickAction) && fnAction("/actions/xroverlay/in/right_click", m_hRightClickAction) &&
                    fnAction("/actions/xroverlay/in/middle_click", m_hMiddleClickAction) && fnAction("/actions/xroverlay/in/grab", m_hGrabAction) &&
                    fnAction("/actions/xroverlay/in/adjust", m_hAdjustAction) && fnAction("/actions/xroverlay/in/pointer", m_hPoseAction) &&
                    fnAction("/actions/xroverlay/out/haptic", m_hHapticAction) &&
                    pInput->GetInputSourceHandle("/user/hand/left", &m_hHandSources[0]) == vr::VRInputError_None &&
                    pInput->GetInputSourceHandle("/user/hand/right", &m_hHandSources[1]) == vr::VRInputError_None;
    m_bInputReady = bOk;
    Log(bOk ? std::format("SteamVR Input actions loaded (rebind them in SteamVR > Controllers): {}", strManifest)
           : std::string{"SteamVR Input handles unavailable: using legacy controller input"});
}

void OverlayManager::InitCursor(ID3D11Device* pDevice, ID3D11DeviceContext* pContext)
{
    m_pCursorTexture = CreateCursorTexture(pDevice, pContext);
    const vr::Texture_t objTexture{m_pCursorTexture.Get(), vr::TextureType_DirectX, vr::ColorSpace_Auto};
    vr::VROverlay()->SetOverlayTexture(m_hCursor, &objTexture);
}

std::vector<xr::TrackedDeviceInfo> OverlayManager::EnumerateTrackedDevices()
{
    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> rgPoses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0.0f, rgPoses.data(), static_cast<std::uint32_t>(rgPoses.size()));
    std::vector<xr::TrackedDeviceInfo> vecDevices;
    for (vr::TrackedDeviceIndex_t uIndex = 0; uIndex < vr::k_unMaxTrackedDeviceCount; ++uIndex) {
        const vr::ETrackedDeviceClass eDeviceClass = vr::VRSystem()->GetTrackedDeviceClass(uIndex);
        if (eDeviceClass != vr::TrackedDeviceClass_Controller && eDeviceClass != vr::TrackedDeviceClass_GenericTracker) {
            continue;
        }
        xr::TrackedDeviceInfo objInfo;
        objInfo.index = uIndex;
        objInfo.deviceClass = eDeviceClass == vr::TrackedDeviceClass_Controller ? xr::DeviceClass::Controller : xr::DeviceClass::GenericTracker;
        objInfo.connected = vr::VRSystem()->IsTrackedDeviceConnected(uIndex);
        objInfo.poseValid = rgPoses[uIndex].bPoseIsValid;
        objInfo.tracking = ToTrackingState(rgPoses[uIndex]);
        objInfo.trackingSystem = StringProperty(uIndex, vr::Prop_TrackingSystemName_String);
        objInfo.model = StringProperty(uIndex, vr::Prop_ModelNumber_String);
        objInfo.serial = StringProperty(uIndex, vr::Prop_SerialNumber_String);
        objInfo.controllerType = StringProperty(uIndex, vr::Prop_ControllerType_String);
        vr::ETrackedPropertyError errHintError = vr::TrackedProp_Success;
        const std::int32_t iHint = vr::VRSystem()->GetInt32TrackedDeviceProperty(uIndex, vr::Prop_ControllerRoleHint_Int32, &errHintError);
        objInfo.role = xr::ResolveRole(static_cast<std::int32_t>(vr::VRSystem()->GetControllerRoleForTrackedDeviceIndex(uIndex)),
                                    errHintError == vr::TrackedProp_Success ? iHint : 0, objInfo.controllerType);
        vecDevices.push_back(std::move(objInfo));
    }
    return vecDevices;
}

void OverlayManager::RefreshDevices()
{
    m_vecDevices = EnumerateTrackedDevices();
    Log(std::format("{} controller/tracker device(s) detected", m_vecDevices.size()));
    for (const xr::TrackedDeviceInfo& objDevice : m_vecDevices) {
        Log("  " + xr::Describe(objDevice));
    }
    m_optLeftWrist = xr::SelectWristDevice(m_vecDevices);
    m_optRightWrist.reset();
    for (const xr::TrackedDeviceInfo& objD : m_vecDevices) {
        if (objD.connected && objD.role == xr::DeviceRole::RightHand && (!m_optRightWrist || objD.index < *m_optRightWrist)) {
            m_optRightWrist = objD.index;
        }
    }
    m_bDevicesDirty = true;
}

bool OverlayManager::PumpEvents()
{
    vr::VREvent_t objEvent{};
    bool bDevicesChanged = false;
    while (vr::VRSystem()->PollNextEvent(&objEvent, sizeof(objEvent))) {
        switch (objEvent.eventType) {
        case vr::VREvent_Quit:
            vr::VRSystem()->AcknowledgeQuit_Exiting();
            return false;
        case vr::VREvent_TrackedDeviceActivated:
        case vr::VREvent_TrackedDeviceDeactivated:
        case vr::VREvent_TrackedDeviceRoleChanged:
        case vr::VREvent_TrackedDeviceUpdated:
            bDevicesChanged = true;
            break;
        default:
            break;
        }
    }
    if (bDevicesChanged) {
        RefreshDevices();
    }
    return true;
}

void OverlayManager::SetCursorVisible(bool bVisible)
{
    if (bVisible == m_bCursorVisible || !m_pCursorTexture) {
        return;
    }
    if (bVisible) {
        vr::VROverlay()->ShowOverlay(m_hCursor);
    } else {
        vr::VROverlay()->HideOverlay(m_hCursor);
    }
    m_bCursorVisible = bVisible;
}

void OverlayManager::Pulse(xr::Hand eHand, float fAmplitude)
{
    if (!m_bHaptics) {
        return;
    }
    const std::size_t nIndex = static_cast<std::size_t>(eHand);
    if (m_bInputReady) {
        vr::VRInput()->TriggerHapticVibrationAction(m_hHapticAction, 0.0f, 0.02f, 160.0f, fAmplitude, m_hHandSources[nIndex]);
        return;
    }
    const vr::TrackedDeviceIndex_t uDevice = vr::VRSystem()->GetTrackedDeviceIndexForControllerRole(ToRole(eHand));
    if (uDevice != vr::k_unTrackedDeviceIndexInvalid) {
        vr::VRSystem()->TriggerHapticPulse(uDevice, 0, static_cast<unsigned short>(3000.0f * fAmplitude));
    }
}

void OverlayManager::ResetPointer()
{
    if (m_pLaser) {
        m_pLaser->Reset();
    }
    m_optGrab.reset();
    SetCursorVisible(false);
}

std::optional<xr::Matrix34> OverlayManager::HeadPose() const
{
    vr::TrackedDevicePose_t objHmd{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0.0f, &objHmd, 1);
    return objHmd.bPoseIsValid ? std::optional<xr::Matrix34>{FromHmd(objHmd.mDeviceToAbsoluteTracking)} : std::nullopt;
}

void OverlayManager::Recenter(std::span<VrPanel* const> spPanels)
{
    const std::optional<xr::Matrix34> optHead = HeadPose();
    if (!optHead) {
        Log("recenter skipped: headset pose is not valid");
        return;
    }
    m_matSpace = xr::YawFrame(*optHead, (*optHead)[1][3] - kFEyeHeight);
    for (VrPanel* pPanel : spPanels) {
        pPanel->Place(m_optLeftWrist, m_optRightWrist, m_matSpace, true);
    }
    m_bLayoutChanged = true;
    Log("window space recentered in front of the headset");
}

void OverlayManager::Detach(VrPanel& objPanel)
{
    const std::optional<xr::Matrix34> optHead = HeadPose();
    if (!optHead) {
        return;
    }
    const xr::Matrix34 matWorld = xr::Translate(xr::YawFrame(*optHead, (*optHead)[1][3] - 0.25f), {0.0f, 0.0f, -0.6f});
    objPanel.SetWorldPose(matWorld, m_matSpace);
    objPanel.SetVisible(true);
    m_bLayoutChanged = true;
}

void OverlayManager::GridView(std::span<VrPanel* const> spPanels)
{
    const std::optional<xr::Matrix34> optHead = HeadPose();
    if (!optHead) {
        return;
    }
    std::vector<VrPanel*> vecWorld;
    std::vector<xr::PanelSize> vecSizes;
    for (VrPanel* pPanel : spPanels) {
        if (pPanel->Anchor() == panels::Anchor::World && pPanel->Visible()) {
            vecWorld.push_back(pPanel);
            vecSizes.push_back({pPanel->WidthMeters(), pPanel->HeightMeters()});
        }
    }
    const std::vector<xr::Matrix34> vecPoses = xr::GridLayout(*optHead, vecSizes, 1.4f, 0.08f);
    for (std::size_t nIndex = 0; nIndex < vecWorld.size(); ++nIndex) {
        vecWorld[nIndex]->SetWorldPose(vecPoses[nIndex], m_matSpace);
    }
    m_bLayoutChanged = true;
    Log(std::format("grid view: arranged {} panel(s)", vecWorld.size()));
}

OverlayManager::HandInput OverlayManager::ReadHand(xr::Hand eHand, float fPredicted,
                                                   const std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount>& rgPoses)
{
    HandInput objIn;
    const std::size_t nIndex = static_cast<std::size_t>(eHand);
    bool bHaveButtons = false;
    if (m_bInputReady) {
        vr::InputPoseActionData_t objPose{};
        if (vr::VRInput()->GetPoseActionDataRelativeToNow(m_hPoseAction, vr::TrackingUniverseStanding, fPredicted, &objPose, sizeof(objPose), m_hHandSources[nIndex]) ==
                vr::VRInputError_None &&
            objPose.bActive && objPose.pose.bPoseIsValid) {
            objIn.pointer = FromHmd(objPose.pose.mDeviceToAbsoluteTracking);
        }
        const auto fnDigital = [&](vr::VRActionHandle_t hAction, bool& bOut) {
            vr::InputDigitalActionData_t objD{};
            if (vr::VRInput()->GetDigitalActionData(hAction, &objD, sizeof(objD), m_hHandSources[nIndex]) == vr::VRInputError_None && objD.bActive) {
                bOut = objD.bState;
                return true;
            }
            return false;
        };
        bHaveButtons = fnDigital(m_hClickAction, objIn.trigger);
        fnDigital(m_hRightClickAction, objIn.rightClick);
        fnDigital(m_hMiddleClickAction, objIn.middleClick);
        fnDigital(m_hGrabAction, objIn.grip);
        vr::InputAnalogActionData_t objA{};
        if (vr::VRInput()->GetAnalogActionData(m_hAdjustAction, &objA, sizeof(objA), m_hHandSources[nIndex]) == vr::VRInputError_None && objA.bActive) {
            objIn.stickX = Deadzone(objA.x);
            objIn.stickY = Deadzone(objA.y);
        }
    }
    const vr::TrackedDeviceIndex_t uDevice = vr::VRSystem()->GetTrackedDeviceIndexForControllerRole(ToRole(eHand));
    if (uDevice != vr::k_unTrackedDeviceIndexInvalid && uDevice < rgPoses.size()) {
        if (!objIn.pointer && rgPoses[uDevice].bPoseIsValid) {
            objIn.pointer = FromHmd(rgPoses[uDevice].mDeviceToAbsoluteTracking);
        }
        if (!bHaveButtons) {
            vr::VRControllerState_t objState{};
            if (vr::VRSystem()->GetControllerState(uDevice, &objState, sizeof(objState))) {
                objIn.trigger = (objState.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) != 0 || objState.rAxis[1].x > 0.6f;
                objIn.grip = (objState.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_Grip)) != 0;
                objIn.rightClick = (objState.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_ApplicationMenu)) != 0;
                objIn.middleClick = (objState.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Touchpad)) != 0;
                objIn.stickX = Deadzone(objState.rAxis[0].x);
                objIn.stickY = Deadzone(objState.rAxis[0].y);
            }
        }
    }
    return objIn;
}

void OverlayManager::Update(std::span<VrPanel* const> spPanels, float fDt)
{
    m_dTime += fDt;
    if (m_vecCurrent.size() != spPanels.size() || !std::equal(m_vecCurrent.begin(), m_vecCurrent.end(), spPanels.begin())) {
        if (m_pLaser) {
            m_pLaser->Reset();
        }
        m_vecCurrent.assign(spPanels.begin(), spPanels.end());
        m_pLaser = std::make_unique<xr::LaserPointer>([this](int iTarget) -> xr::PointerSink* {
            return iTarget >= 0 && static_cast<std::size_t>(iTarget) < m_vecCurrent.size() ? m_vecCurrent[static_cast<std::size_t>(iTarget)]->Sink() : nullptr;
        });
        m_bDevicesDirty = true;
    }
    for (VrPanel* pPanel : spPanels) {
        pPanel->Place(m_optLeftWrist, m_optRightWrist, m_matSpace, m_bDevicesDirty);
    }
    m_bDevicesDirty = false;

    const float fPredicted = PredictedSecondsToPhotons();
    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> rgPoses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, fPredicted, rgPoses.data(), static_cast<std::uint32_t>(rgPoses.size()));
    const vr::TrackedDevicePose_t& objHmd = rgPoses[vr::k_unTrackedDeviceIndex_Hmd];
    const std::optional<xr::Vec3> optEye = objHmd.bPoseIsValid ? std::optional<xr::Vec3>{xr::Column(FromHmd(objHmd.mDeviceToAbsoluteTracking), 3)} : std::nullopt;

    std::vector<std::optional<xr::Matrix34>> vecWorld(spPanels.size());
    for (std::size_t nP = 0; nP < spPanels.size(); ++nP) {
        vecWorld[nP] = spPanels[nP]->WorldPose(rgPoses, m_matSpace);
        const bool bGrabbed = m_optGrab && m_optGrab->panel == spPanels[nP];
        const bool bFacing = bGrabbed || (vecWorld[nP] && optEye && xr::IsFacing(*vecWorld[nP], *optEye, xr::kFacingThreshold));
        spPanels[nP]->Fade(bFacing, fDt);
    }

    if (m_bInputReady) {
        vr::VRActiveActionSet_t objActive{};
        objActive.ulActionSet = m_hActionSet;
        objActive.ulRestrictedToDevice = vr::k_ulInvalidInputValueHandle;
        objActive.nPriority = m_bBlockInput && m_bWantBlock ? vr::k_nActionSetOverlayGlobalPriorityMax : 0;
        vr::VRInput()->UpdateActionState(&objActive, sizeof(objActive), 1);
        m_bBlocking = objActive.nPriority != 0;
    }

    xr::LaserFrame objFrame;
    objFrame.time = m_dTime;
    std::array<std::optional<xr::OverlayHit>, 2> rgHits;
    std::array<HandInput, 2> rgInputs;
    bool bAnyHit = false;
    for (const xr::Hand eHand : kRgHands) {
        const std::size_t nIndex = static_cast<std::size_t>(eHand);
        rgInputs[nIndex] = ReadHand(eHand, fPredicted, rgPoses);
        const HandInput& objIn = rgInputs[nIndex];
        const vr::TrackedDeviceIndex_t uDevice = vr::VRSystem()->GetTrackedDeviceIndexForControllerRole(ToRole(eHand));
        xr::HandSample& objSample = objFrame[eHand];
        objSample.trigger = objIn.trigger;
        objSample.rightClick = objIn.rightClick;
        objSample.middleClick = objIn.middleClick;
        objSample.tracked = objIn.pointer.has_value() && !(m_optGrab && (m_optGrab->hand == eHand || m_optGrab->pinching));
        if (!objIn.pointer) {
            continue;
        }
        const xr::Ray objRay = xr::PointerRay(*objIn.pointer);
        for (std::size_t nP = 0; nP < spPanels.size(); ++nP) {
            VrPanel& objPanel = *spPanels[nP];
            if (!vecWorld[nP] || objPanel.Alpha() < 0.5f || !objPanel.Visible() || (objPanel.AttachedDevice() && *objPanel.AttachedDevice() == uDevice)) {
                continue;
            }
            const std::optional<xr::OverlayHit> optHit =
                xr::IntersectCurvedOverlay(*vecWorld[nP], objPanel.WidthMeters(), objPanel.HeightMeters(), objPanel.Curvature(), objRay, kFMaxPointerDistanceMeters);
            if (optHit && (!rgHits[nIndex] || optHit->distance < rgHits[nIndex]->distance)) {
                rgHits[nIndex] = optHit;
                objSample.target = static_cast<int>(nP);
            }
        }
        if (rgHits[nIndex]) {
            objSample.hit = true;
            objSample.uv = {rgHits[nIndex]->u, rgHits[nIndex]->v};
            bAnyHit = bAnyHit || objSample.tracked;
        }
    }

    for (const xr::Hand eHand : kRgHands) {
        const std::size_t nIndex = static_cast<std::size_t>(eHand);
        const HandInput& objIn = rgInputs[nIndex];
        const bool bGripRising = objIn.grip && !m_rgPreviousGrip[nIndex];
        m_rgPreviousGrip[nIndex] = objIn.grip;
        if (!m_optGrab && bGripRising && rgHits[nIndex] && objIn.pointer) {
            VrPanel* pPanel = spPanels[static_cast<std::size_t>(objFrame[eHand].target)];
            const xr::Matrix34& matPanelWorld = *vecWorld[static_cast<std::size_t>(objFrame[eHand].target)];
            m_optGrab = Grab{eHand, pPanel, xr::Compose(xr::InverseRigid(*objIn.pointer), matPanelWorld), false};
            if (m_pLaser && m_pLaser->ActiveHand() == eHand) {
                m_pLaser->Reset();
            }
            Pulse(eHand, 0.5f);
        } else if (m_optGrab && eHand != m_optGrab->hand && bGripRising && objIn.pointer && rgInputs[static_cast<std::size_t>(m_optGrab->hand)].pointer) {
            const xr::Vec3 vA = xr::Column(*objIn.pointer, 3);
            const xr::Vec3 vB = xr::Column(*rgInputs[static_cast<std::size_t>(m_optGrab->hand)].pointer, 3);
            m_optGrab->pinching = true;
            m_optGrab->pinchDistance = xr::Distance(vA, vB);
            m_optGrab->pinchWidth = m_optGrab->panel->WidthMeters();
            if (m_pLaser && m_pLaser->ActiveHand() == eHand) {
                m_pLaser->Reset();
            }
            Pulse(eHand, 0.5f);
        }
    }
    if (m_optGrab && m_optGrab->pinching) {
        const xr::Hand eOther = m_optGrab->hand == xr::Hand::Left ? xr::Hand::Right : xr::Hand::Left;
        const HandInput& objA = rgInputs[static_cast<std::size_t>(m_optGrab->hand)];
        const HandInput& objB = rgInputs[static_cast<std::size_t>(eOther)];
        if (objA.grip && objB.grip && objA.pointer && objB.pointer) {
            m_optGrab->panel->SetWidth(xr::PinchWidth(m_optGrab->pinchWidth, m_optGrab->pinchDistance, xr::Distance(xr::Column(*objA.pointer, 3), xr::Column(*objB.pointer, 3))));
        } else {
            m_optGrab->pinching = false;
            m_bLayoutChanged = true;
        }
    }
    if (m_optGrab) {
        const std::size_t nIndex = static_cast<std::size_t>(m_optGrab->hand);
        const HandInput& objIn = rgInputs[nIndex];
        const xr::Hand eOther = m_optGrab->hand == xr::Hand::Left ? xr::Hand::Right : xr::Hand::Left;
        const std::optional<std::uint32_t> optOtherWrist = eOther == xr::Hand::Left ? m_optLeftWrist : m_optRightWrist;
        const panels::Anchor eOtherAnchor = eOther == xr::Hand::Left ? panels::Anchor::LeftWrist : panels::Anchor::RightWrist;
        bool bNearWrist = false;
        if (optOtherWrist && objIn.pointer && rgPoses[*optOtherWrist].bPoseIsValid) {
            const xr::Matrix34 matSlot = xr::Compose(FromHmd(rgPoses[*optOtherWrist].mDeviceToAbsoluteTracking), WristTransformFor(eOtherAnchor));
            const xr::Matrix34 matCurrent = xr::Compose(*objIn.pointer, m_optGrab->relative);
            bNearWrist = xr::IsNear(xr::Column(matCurrent, 3), xr::Column(matSlot, 3), m_fKWristSnapMeters);
        }
        if (m_optGrab->pinching) {
            bNearWrist = false;
        }
        if (bNearWrist && !m_optGrab->nearWrist) {
            Pulse(m_optGrab->hand, 0.6f);
            Pulse(eOther, 0.6f);
        }
        m_optGrab->nearWrist = bNearWrist;
        const bool bCloseRising = objIn.rightClick && !m_rgPreviousGrabClose[nIndex];
        if (bCloseRising) {
            m_optGrab->panel->SetVisible(false);
            m_optGrab.reset();
            m_bLayoutChanged = true;
            Pulse(static_cast<xr::Hand>(nIndex), 0.3f);
        } else if (!objIn.grip || !objIn.pointer) {
            if (bNearWrist) {
                m_optGrab->panel->SetAnchor(eOtherAnchor);
            }
            m_optGrab.reset();
            m_bLayoutChanged = true;
        } else {
            m_optGrab->relative[2][3] -= objIn.stickY * kFPushSpeed * fDt;
            if (objIn.stickX != 0.0f && !m_optGrab->pinching) {
                m_optGrab->panel->SetWidth(m_optGrab->panel->WidthMeters() * (1.0f + objIn.stickX * kFScaleSpeed * fDt));
            }
            m_optGrab->panel->SetWorldPose(xr::Compose(*objIn.pointer, m_optGrab->relative), m_matSpace);
        }
    }

    for (const xr::Hand eHand : kRgHands) {
        m_rgPreviousGrabClose[static_cast<std::size_t>(eHand)] = rgInputs[static_cast<std::size_t>(eHand)].rightClick;
    }
    m_bWantBlock = bAnyHit || m_optGrab.has_value();

    const xr::LaserOutput objOut = m_pLaser->Update(objFrame);
    if (objOut.pressed && objOut.activeHand) {
        Pulse(*objOut.activeHand, 0.4f);
    }
    if ((objOut.longPressed || objOut.altClicked) && objOut.activeHand) {
        Pulse(*objOut.activeHand, 0.7f);
    }
    if (objOut.activeHand && objOut.target && !m_optGrab) {
        const float fStick = rgInputs[static_cast<std::size_t>(*objOut.activeHand)].stickY;
        if (fStick != 0.0f && m_fnScroll) {
            m_fnScroll(*spPanels[static_cast<std::size_t>(*objOut.target)], fStick * kFScrollSpeed * fDt);
        }
    }
    if (objOut.cursor && objOut.activeHand && objOut.target) {
        const std::size_t nH = static_cast<std::size_t>(*objOut.activeHand);
        const std::size_t nP = static_cast<std::size_t>(*objOut.target);
        if (rgHits[nH] && vecWorld[nP]) {
            const xr::Matrix34 matPose = xr::CurvedCursorPose(*vecWorld[nP], spPanels[nP]->WidthMeters(), spPanels[nP]->Curvature(), rgHits[nH]->u, rgHits[nH]->point,
                                                           kFCursorLiftMeters);
            const vr::HmdMatrix34_t matTransform = ToHmd(matPose);
            vr::VROverlay()->SetOverlayTransformAbsolute(m_hCursor, vr::TrackingUniverseStanding, &matTransform);
            SetCursorVisible(true);
            return;
        }
    }
    SetCursorVisible(false);
}

OverlayManager::Telemetry OverlayManager::ReadTelemetry()
{
    const auto tpNow = std::chrono::steady_clock::now();
    const auto durElapsed = tpNow - m_tpTelemetryTime;
    if (m_bHavePresents && durElapsed < std::chrono::seconds(1)) {
        return m_objTelemetry;
    }
    std::optional<float> optFps;
    if (vr::IVRCompositor* pCompositor = vr::VRCompositor()) {
        vr::Compositor_CumulativeStats objStats{};
        pCompositor->GetCumulativeStats(&objStats, sizeof(objStats));
        const double dSeconds = std::chrono::duration<double>(durElapsed).count();
        if (m_bHavePresents && objStats.m_nNumFramePresents > m_uLastPresents && dSeconds > 0.0) {
            optFps = static_cast<float>(static_cast<double>(objStats.m_nNumFramePresents - m_uLastPresents) / dSeconds);
        }
        m_uLastPresents = objStats.m_nNumFramePresents;
    }
    m_bHavePresents = true;
    m_tpTelemetryTime = tpNow;
    if (!optFps) {
        vr::ETrackedPropertyError errError = vr::TrackedProp_Success;
        const float fHz = vr::VRSystem()->GetFloatTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd, vr::Prop_DisplayFrequency_Float, &errError);
        if (errError == vr::TrackedProp_Success && fHz > 0.0f) {
            optFps = fHz;
        }
    }
    m_objTelemetry = {optFps};
    return m_objTelemetry;
}
