#pragma once

#include "core/core_interaction.hpp"
#include "core/core_overlay_math.hpp"
#include "panels/panels_config.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include <d3d11.h>
#include <wrl/client.h>

#include <openvr.h>

class VrPanel final {
public:
    VrPanel(const panels::PanelSpec& objSpec, xr::PointerSink* pSink);
    ~VrPanel();

    VrPanel(const VrPanel&) = delete;
    VrPanel& operator=(const VrPanel&) = delete;
    VrPanel(VrPanel&&) = delete;
    VrPanel& operator=(VrPanel&&) = delete;

    [[nodiscard]] const std::string& Id() const noexcept { return m_strId; }
    [[nodiscard]] xr::PointerSink* Sink() const noexcept { return m_pSink; }
    [[nodiscard]] panels::Anchor Anchor() const noexcept { return m_objState.anchor; }
    [[nodiscard]] const panels::PanelState& State() const noexcept { return m_objState; }
    [[nodiscard]] bool Visible() const noexcept { return m_objState.visible; }
    [[nodiscard]] float WidthMeters() const noexcept { return m_objState.widthMeters; }
    [[nodiscard]] float HeightMeters() const noexcept;
    [[nodiscard]] float Curvature() const noexcept { return m_objState.curvature; }
    [[nodiscard]] float Alpha() const noexcept { return m_fAlpha; }
    [[nodiscard]] bool HasTexture() const noexcept { return m_pTexture != nullptr; }
    [[nodiscard]] std::optional<std::uint32_t> AttachedDevice() const noexcept { return m_optAttached; }

    void Submit(ID3D11Texture2D* pTexture, unsigned uPixelWidth, unsigned uPixelHeight);
    void ApplyState(const panels::PanelState& objState);
    void SetVisible(bool bVisible);
    void SetAnchor(panels::Anchor eAnchor);
    void SetCurvature(float fCurvature);
    void SetWidth(float fWidthMeters);
    void SetWorldPose(const xr::Matrix34& matWorld, const xr::Matrix34& matSpace);
    void Place(std::optional<std::uint32_t> optLeftWrist, std::optional<std::uint32_t> optRightWrist, const xr::Matrix34& matSpace, bool bForce);
    [[nodiscard]] std::optional<xr::Matrix34> WorldPose(const std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount>& rgPoses,
                                                        const xr::Matrix34& matSpace) const;
    void Fade(bool bShow, float fDtSeconds);

private:
    void ApplyAlpha();

    std::string m_strId;
    xr::PointerSink* m_pSink;
    vr::VROverlayHandle_t m_hHandle = vr::k_ulOverlayHandleInvalid;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pTexture;
    unsigned m_uPixelWidth;
    unsigned m_uPixelHeight;
    panels::PanelState m_objState;
    std::optional<std::uint32_t> m_optAttached;
    bool m_bPlacedOnce = false;
    bool m_bShown = false;
    float m_fAlpha = 0.0f;
    float m_fAppliedAlpha = -1.0f;
};

[[nodiscard]] xr::Matrix34 WristTransformFor(panels::Anchor eAnchor) noexcept;
