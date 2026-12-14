#pragma once

#include "core/core_interaction.hpp"
#include "core/core_laser_pointer.hpp"
#include "core/core_overlay_math.hpp"
#include "core/core_tracked_devices.hpp"
#include "core/core_vr_panel.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <d3d11.h>
#include <wrl/client.h>

#include <openvr.h>

class OverlayManager final {
public:
    struct Telemetry {
        std::optional<float> fps;
    };

    using ScrollHandler = std::function<void(VrPanel& objPanel, float fNotches)>;

    explicit OverlayManager(const std::filesystem::path& objActionManifest);
    ~OverlayManager();

    OverlayManager(const OverlayManager&) = delete;
    OverlayManager& operator=(const OverlayManager&) = delete;
    OverlayManager(OverlayManager&&) = delete;
    OverlayManager& operator=(OverlayManager&&) = delete;

    [[nodiscard]] std::int32_t AdapterIndex() const noexcept;
    void InitCursor(ID3D11Device* pDevice, ID3D11DeviceContext* pContext);
    [[nodiscard]] bool PumpEvents();
    void Update(std::span<VrPanel* const> spPanels, float fDtSeconds);
    void Recenter(std::span<VrPanel* const> spPanels);
    void GridView(std::span<VrPanel* const> spPanels);
    void Detach(VrPanel& objPanel);
    void ResetPointer();
    void SetInputBlocking(bool bEnabled) noexcept { m_bBlockInput = bEnabled; }
    void SetHaptics(bool bEnabled) noexcept { m_bHaptics = bEnabled; }
    void SetScrollHandler(ScrollHandler fnHandler) { m_fnScroll = std::move(fnHandler); }
    [[nodiscard]] bool InputBlocked() const noexcept { return m_bBlocking; }
    [[nodiscard]] bool TakeLayoutChanged() noexcept { return std::exchange(m_bLayoutChanged, false); }
    [[nodiscard]] const xr::Matrix34& Space() const noexcept { return m_matSpace; }
    [[nodiscard]] bool LeftWristTracked() const noexcept { return m_optLeftWrist.has_value(); }
    [[nodiscard]] Telemetry ReadTelemetry();

    [[nodiscard]] static std::vector<xr::TrackedDeviceInfo> EnumerateTrackedDevices();

private:
    struct Grab {
        xr::Hand hand;
        VrPanel* panel;
        xr::Matrix34 relative;
        bool nearWrist = false;
        bool pinching = false;
        float pinchDistance = 0.0f;
        float pinchWidth = 0.0f;
    };
    static constexpr float m_fKWristSnapMeters = 0.16f;
    std::array<bool, 2> m_rgPreviousGrabClose{false, false};

    struct HandInput {
        std::optional<xr::Matrix34> pointer;
        bool trigger = false;
        bool rightClick = false;
        bool middleClick = false;
        bool grip = false;
        float stickX = 0.0f;
        float stickY = 0.0f;
    };

    void InitInput(const std::filesystem::path& objActionManifest);
    void RefreshDevices();
    void SetCursorVisible(bool bVisible);
    void Pulse(xr::Hand eHand, float fAmplitude);
    [[nodiscard]] HandInput ReadHand(xr::Hand eHand, float fPredicted, const std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount>& rgPoses);
    [[nodiscard]] std::optional<xr::Matrix34> HeadPose() const;

    std::unique_ptr<xr::LaserPointer> m_pLaser;
    std::vector<VrPanel*> m_vecCurrent;
    vr::VROverlayHandle_t m_hCursor = vr::k_ulOverlayHandleInvalid;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pCursorTexture;
    bool m_bCursorVisible = false;
    bool m_bInputReady = false;
    vr::VRActionSetHandle_t m_hActionSet = vr::k_ulInvalidActionSetHandle;
    vr::VRActionHandle_t m_hClickAction = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t m_hRightClickAction = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t m_hMiddleClickAction = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t m_hGrabAction = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t m_hAdjustAction = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t m_hPoseAction = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t m_hHapticAction = vr::k_ulInvalidActionHandle;
    std::array<vr::VRInputValueHandle_t, 2> m_hHandSources{vr::k_ulInvalidInputValueHandle, vr::k_ulInvalidInputValueHandle};
    std::vector<xr::TrackedDeviceInfo> m_vecDevices;
    std::optional<std::uint32_t> m_optLeftWrist;
    std::optional<std::uint32_t> m_optRightWrist;
    bool m_bDevicesDirty = true;
    xr::Matrix34 m_matSpace = xr::Identity();
    std::optional<Grab> m_optGrab;
    std::array<bool, 2> m_rgPreviousGrip{false, false};
    bool m_bBlockInput = false;
    bool m_bBlocking = false;
    bool m_bWantBlock = false;
    bool m_bHaptics = true;
    bool m_bLayoutChanged = false;
    double m_dTime = 0.0;
    ScrollHandler m_fnScroll;
    Telemetry m_objTelemetry;
    std::chrono::steady_clock::time_point m_tpTelemetryTime{};
    std::uint32_t m_uLastPresents = 0;
    bool m_bHavePresents = false;
};
