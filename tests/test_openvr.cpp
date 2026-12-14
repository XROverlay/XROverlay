#include "test_framework.hpp"

#include "app/app_panel_startup.hpp"
#include "core/core_overlay_setup.hpp"

#include <openvr.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

struct TestOverlay {
    static constexpr vr::VROverlayHandle_t m_hKHandle = 41;
    const char* m_pchFailure = "";
    unsigned m_uDestroyed = 0;
    vr::VROverlayHandle_t m_hNextHandle = m_hKHandle;
    vr::VROverlayHandle_t m_hDestroyedHandle = vr::k_ulOverlayHandleInvalid;

    vr::EVROverlayError Result(std::string_view svOperation) const
    {
        return svOperation == m_pchFailure ? vr::VROverlayError_RequestFailed : vr::VROverlayError_None;
    }

    vr::EVROverlayError CreateOverlay(const char*, const char*, vr::VROverlayHandle_t* hHandle)
    {
        *hHandle = m_hNextHandle++;
        return Result("CreateOverlay");
    }
    vr::EVROverlayError DestroyOverlay(vr::VROverlayHandle_t hHandle)
    {
        m_hDestroyedHandle = hHandle;
        ++m_uDestroyed;
        return vr::VROverlayError_None;
    }
    const char* GetOverlayErrorNameFromEnum(vr::EVROverlayError) const { return "RequestFailed"; }

    vr::EVROverlayError SetOverlayFlag(vr::VROverlayHandle_t, vr::VROverlayFlags, bool) const { return Result("SetOverlayFlag"); }
    vr::EVROverlayError SetOverlayInputMethod(vr::VROverlayHandle_t, vr::VROverlayInputMethod) const { return Result("SetOverlayInputMethod"); }
    vr::EVROverlayError SetOverlayWidthInMeters(vr::VROverlayHandle_t, float) const { return Result("SetOverlayWidthInMeters"); }
    vr::EVROverlayError SetOverlayCurvature(vr::VROverlayHandle_t, float) const { return Result("SetOverlayCurvature"); }
    vr::EVROverlayError SetOverlayAlpha(vr::VROverlayHandle_t, float) const { return Result("SetOverlayAlpha"); }
    vr::EVROverlayError SetOverlaySortOrder(vr::VROverlayHandle_t, std::uint32_t) const { return Result("SetOverlaySortOrder"); }
    vr::EVROverlayError SetOverlayTransformTrackedDeviceRelative(vr::VROverlayHandle_t, vr::TrackedDeviceIndex_t,
                                                               const vr::HmdMatrix34_t*) const
    {
        return Result("SetOverlayTransformTrackedDeviceRelative");
    }
};

struct PanelOverlay {
    explicit PanelOverlay(TestOverlay& objOverlay)
        : m_objApi(objOverlay), m_hHandle(xr::CreatePanelOverlay(objOverlay, "test.panel", "Test panel", 0.3f, 0.0f))
    {
    }
    ~PanelOverlay() { m_objApi.DestroyOverlay(m_hHandle); }

    TestOverlay& m_objApi;
    vr::VROverlayHandle_t m_hHandle;
};

struct PendingPanel {
    int m_iHost = 0;
    std::unique_ptr<PanelOverlay> m_pPanel;
};

}

XR_TEST(openvr, runtime_dll_loads_and_resolves_symbols)
{
    XR_CHECK(std::string_view{vr::VR_GetVRInitErrorAsSymbol(vr::VRInitError_None)} == "VRInitError_None");
}

XR_TEST(openvr, runtime_installation_query_does_not_start_steamvr)
{
    [[maybe_unused]] const bool bInstalled = vr::VR_IsRuntimeInstalled();
    XR_CHECK(true);
}

XR_TEST(openvr, header_matches_overlay_interface_version)
{
    XR_CHECK(std::string_view{vr::IVROverlay_Version}.starts_with("IVROverlay_"));
    XR_CHECK(vr::k_ulOverlayHandleInvalid == 0);
}

XR_TEST(openvr, panel_setup_releases_only_an_acquired_handle)
{
    for (const char* pchOperation : {"CreateOverlay", "SetOverlayFlag", "SetOverlayInputMethod"}) {
        TestOverlay objOverlay{pchOperation};
        try {
            static_cast<void>(xr::CreatePanelOverlay(objOverlay, "test.panel", "Test panel", 0.3f, 0.0f));
            XR_CHECK(false);
        } catch (const std::runtime_error& objError) {
            XR_CHECK(std::string_view{objError.what()}.starts_with(pchOperation));
        }
        XR_CHECK(objOverlay.m_uDestroyed == (std::string_view{pchOperation} == "CreateOverlay" ? 0u : 1u));
        if (objOverlay.m_uDestroyed) {
            XR_CHECK(objOverlay.m_hDestroyedHandle == TestOverlay::m_hKHandle);
        }
    }
    TestOverlay objOverlay;
    XR_CHECK(xr::CreatePanelOverlay(objOverlay, "test.panel", "Test panel", 0.3f, 0.0f) == TestOverlay::m_hKHandle);
    XR_CHECK(objOverlay.m_uDestroyed == 0);
}

XR_TEST(openvr, toast_setup_releases_only_an_acquired_handle)
{
    for (const char* pchOperation : {"CreateOverlay", "SetOverlayFlag", "SetOverlayWidthInMeters", "SetOverlaySortOrder",
                                  "SetOverlayTransformTrackedDeviceRelative"}) {
        TestOverlay objOverlay{pchOperation};
        try {
            static_cast<void>(xr::CreateToastOverlay(objOverlay));
            XR_CHECK(false);
        } catch (const std::runtime_error& objError) {
            XR_CHECK(std::string_view{objError.what()}.starts_with(pchOperation));
        }
        XR_CHECK(objOverlay.m_uDestroyed == (std::string_view{pchOperation} == "CreateOverlay" ? 0u : 1u));
        if (objOverlay.m_uDestroyed) {
            XR_CHECK(objOverlay.m_hDestroyedHandle == TestOverlay::m_hKHandle);
        }
    }
    TestOverlay objOverlay;
    XR_CHECK(xr::CreateToastOverlay(objOverlay) == TestOverlay::m_hKHandle);
    XR_CHECK(objOverlay.m_uDestroyed == 0);
}

XR_TEST(openvr, failed_panel_setup_keeps_live_host_and_overlay_lists_intact)
{
    TestOverlay objOverlay;
    std::vector<std::unique_ptr<PendingPanel>> vecOwners;
    std::vector<PanelOverlay*> vecOverlays;
    std::vector<int*> vecHosts;
    const auto fnCreate = [&](PendingPanel&) { return std::make_unique<PanelOverlay>(objOverlay); };
    const auto fnRegisterHost = [&](PendingPanel& objPanel) { vecHosts.push_back(&objPanel.m_iHost); };
    PendingPanel& objFirst = app::InstallPanel(std::make_unique<PendingPanel>(), vecOwners, vecOverlays, fnCreate, fnRegisterHost);

    objOverlay.m_pchFailure = "SetOverlayInputMethod";
    try {
        app::InstallPanel(std::make_unique<PendingPanel>(), vecOwners, vecOverlays, fnCreate, fnRegisterHost);
        XR_CHECK(false);
    } catch (const std::runtime_error&) {
    }
    XR_CHECK(objOverlay.m_uDestroyed == 1);
    XR_CHECK(objOverlay.m_hDestroyedHandle == TestOverlay::m_hKHandle + 1);
    XR_CHECK(vecOwners.size() == 1 && vecOwners.front().get() == &objFirst);
    XR_CHECK(vecOverlays.size() == 1 && vecOverlays.front() == objFirst.m_pPanel.get());
    XR_CHECK(vecHosts.size() == 1 && vecHosts.front() == &objFirst.m_iHost);

    objOverlay.m_pchFailure = "";
    try {
        app::InstallPanel(std::make_unique<PendingPanel>(), vecOwners, vecOverlays, fnCreate,
                          [](PendingPanel&) { throw std::runtime_error("registration failed"); });
        XR_CHECK(false);
    } catch (const std::runtime_error&) {
    }
    XR_CHECK(objOverlay.m_uDestroyed == 2);
    XR_CHECK(objOverlay.m_hDestroyedHandle == TestOverlay::m_hKHandle + 2);
    XR_CHECK(vecOwners.size() == 1 && vecOwners.front().get() == &objFirst);
    XR_CHECK(vecOverlays.size() == 1 && vecOverlays.front() == objFirst.m_pPanel.get());
    XR_CHECK(vecHosts.size() == 1 && vecHosts.front() == &objFirst.m_iHost);
}
