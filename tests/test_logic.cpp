#include "test_framework.hpp"

#include "app/app_command_line.hpp"
#include "core/core_interaction.hpp"
#include "core/core_tracked_devices.hpp"

#include <string_view>
#include <vector>

namespace {

app::ParseResult Parse(std::initializer_list<std::string_view> objArgs)
{
    const std::vector<std::string_view> vecList(objArgs);
    return app::ParseCommandLine(vecList);
}

xr::TrackedDeviceInfo Device(std::uint32_t uIndex, xr::DeviceClass eCls, xr::DeviceRole eRole, bool bConnected = true)
{
    xr::TrackedDeviceInfo objInfo;
    objInfo.index = uIndex;
    objInfo.deviceClass = eCls;
    objInfo.role = eRole;
    objInfo.connected = bConnected;
    objInfo.tracking = bConnected ? xr::TrackingState::Ok : xr::TrackingState::NotConnected;
    return objInfo;
}

static_assert(xr::HitCard({0.5f, 0.5f}));
static_assert(!xr::HitCard({0.0f, 0.0f}));
static_assert(xr::FromOpenVrMouse(0.25f, 0.0f).v == 1.0f);

}

XR_TEST(cli, no_arguments_runs_vr_on_the_wrist)
{
    const auto objR = Parse({});
    XR_CHECK(objR.Ok());
    XR_CHECK(objR.options.mode == app::RunMode::Vr);
    XR_CHECK(!objR.options.world);
    XR_CHECK(!objR.options.showHelp);
}

XR_TEST(cli, preview_flag_selects_preview_mode)
{
    const auto objR = Parse({"--preview"});
    XR_CHECK(objR.Ok());
    XR_CHECK(objR.options.mode == app::RunMode::Preview);
}

XR_TEST(cli, wrist_test_flag_stays_in_vr_mode)
{
    const auto objR = Parse({"--wrist-test"});
    XR_CHECK(objR.Ok());
    XR_CHECK(objR.options.mode == app::RunMode::Vr);
    XR_CHECK(objR.options.wristTest);
}

XR_TEST(cli, help_aliases)
{
    for (const std::string_view svFlag : {"--help", "-h", "/?"}) {
        const auto objR = Parse({svFlag});
        XR_CHECK(objR.Ok());
        XR_CHECK(objR.options.showHelp);
    }
    XR_CHECK(app::Usage().find("--preview") != std::string_view::npos);
    XR_CHECK(app::Usage().find("--wrist-test") != std::string_view::npos);
}

XR_TEST(cli, rejects_unknown_and_conflicting_arguments)
{
    const auto objUnknown = Parse({"--preview", "--bogus"});
    XR_CHECK(!objUnknown.Ok());
    XR_CHECK(objUnknown.error.find("--bogus") != std::string::npos);

    const auto objConflict = Parse({"--wrist-test", "--preview"});
    XR_CHECK(!objConflict.Ok());
    XR_CHECK(!Parse({"--world", "--preview"}).Ok());
    XR_CHECK(!Parse({"--world", "--wrist-test"}).Ok());

    const auto objWorld = Parse({"--world"});
    XR_CHECK(objWorld.Ok() && objWorld.options.world && objWorld.options.mode == app::RunMode::Vr);
    XR_CHECK(app::Usage().find("--world") != std::string_view::npos);

    const auto objCaseSensitive = Parse({"--PREVIEW"});
    XR_CHECK(!objCaseSensitive.Ok());
}

XR_TEST(cli, layout_option_accepts_separate_and_inline_forms)
{
    const auto objSeparate = Parse({"--preview", "--layout", "custom/ui.xrui"});
    XR_CHECK(objSeparate.Ok());
    XR_CHECK(objSeparate.options.layoutPath == "custom/ui.xrui");
    XR_CHECK(objSeparate.options.mode == app::RunMode::Preview);

    const auto objInline = Parse({"--layout=wrist.xrui", "--wrist-test"});
    XR_CHECK(objInline.Ok());
    XR_CHECK(objInline.options.layoutPath == "wrist.xrui");
    XR_CHECK(objInline.options.wristTest);

    XR_CHECK(!Parse({"--layout"}).Ok());
    XR_CHECK(!Parse({"--layout="}).Ok());
    XR_CHECK(app::Usage().find("--layout") != std::string_view::npos);
}

XR_TEST(cli, value_options_keep_their_existing_token_rules)
{
    const auto objResult = Parse({"--layout=first", "--theme", "--preview", "--layout=second=part"});
    XR_CHECK(objResult.Ok());
    XR_CHECK(objResult.options.layoutPath == "second=part");
    XR_CHECK(objResult.options.theme == "--preview");
    XR_CHECK(objResult.options.mode == app::RunMode::Vr);
    XR_CHECK(Parse({"--theme"}).error == "--theme needs a theme name, like glass_dark");
    XR_CHECK(Parse({"--theme=", "glass_dark"}).error == "--theme needs a theme name, like glass_dark");
    XR_CHECK(Parse({"--help=1"}).error == "unknown argument: --help=1");
}

XR_TEST(interaction, hit_test_respects_inset_and_rounded_corners)
{
    XR_CHECK(xr::HitCard({0.5f, 0.5f}));
    XR_CHECK(!xr::HitCard({2.0f / 512.0f, 0.5f}));
    XR_CHECK(xr::HitCard({6.0f / 512.0f, 0.5f}));
    XR_CHECK(!xr::HitCard({6.0f / 512.0f, 6.0f / 256.0f}));
    XR_CHECK(xr::HitCard({28.0f / 512.0f, 28.0f / 256.0f}));
    XR_CHECK(!xr::HitCard({-0.1f, 0.5f}));
    XR_CHECK(!xr::HitCard({0.5f, 1.1f}));
}

XR_TEST(interaction, openvr_mouse_is_flipped_from_gl_space)
{
    const xr::Uv uvBottomLeft = xr::FromOpenVrMouse(0.0f, 0.0f);
    XR_CHECK_NEAR(uvBottomLeft.u, 0.0, 0.0);
    XR_CHECK_NEAR(uvBottomLeft.v, 1.0, 0.0);
    const xr::Uv uvMid = xr::FromOpenVrMouse(0.3f, 0.6f);
    XR_CHECK_NEAR(uvMid.u, 0.3, 1e-6);
    XR_CHECK_NEAR(uvMid.v, 0.4, 1e-6);
}

XR_TEST(interaction, client_to_uv_maps_overlay_rect)
{
    const xr::Rect rcRect{100.0f, 50.0f, 400.0f, 200.0f};
    const xr::Uv uvA = xr::ClientToUv(rcRect, 100.0f, 50.0f);
    const xr::Uv uvB = xr::ClientToUv(rcRect, 500.0f, 250.0f);
    const xr::Uv uvC = xr::ClientToUv(rcRect, 300.0f, 150.0f);
    XR_CHECK_NEAR(uvA.u, 0.0, 1e-6);
    XR_CHECK_NEAR(uvA.v, 0.0, 1e-6);
    XR_CHECK_NEAR(uvB.u, 1.0, 1e-6);
    XR_CHECK_NEAR(uvB.v, 1.0, 1e-6);
    XR_CHECK_NEAR(uvC.u, 0.5, 1e-6);
    XR_CHECK_NEAR(uvC.v, 0.5, 1e-6);
    XR_CHECK(xr::ClientToUv({0, 0, 0, 0}, 1.0f, 1.0f).u < 0.0f);
}

XR_TEST(interaction, hover_press_click_sequence)
{
    xr::OverlayInteraction objUi;
    XR_CHECK(objUi.OnMove({0.0f, 0.0f}) == xr::InteractionChange::None);
    XR_CHECK(objUi.OnMove({0.5f, 0.5f}) == xr::InteractionChange::HoverEnter);
    XR_CHECK(objUi.OnMove({0.6f, 0.5f}) == xr::InteractionChange::None);
    XR_CHECK(objUi.OnDown({0.6f, 0.5f}) == xr::InteractionChange::Press);
    XR_CHECK(objUi.State().pressed);
    XR_CHECK(objUi.OnDown({0.6f, 0.5f}) == xr::InteractionChange::None);
    XR_CHECK(objUi.OnUp({0.6f, 0.5f}) == xr::InteractionChange::Click);
    XR_CHECK(objUi.State().clicks == 1);
    XR_CHECK(objUi.OnMove({0.99f, 0.99f}) == xr::InteractionChange::HoverLeave);
}

XR_TEST(interaction, drag_off_card_releases_without_click)
{
    xr::OverlayInteraction objUi;
    XR_CHECK(objUi.OnDown({0.5f, 0.5f}) == xr::InteractionChange::Press);
    XR_CHECK(objUi.OnUp({0.999f, 0.5f}) == xr::InteractionChange::Release);
    XR_CHECK(objUi.State().clicks == 0);
    XR_CHECK(!objUi.State().pressed);
}

XR_TEST(interaction, press_outside_card_is_ignored)
{
    xr::OverlayInteraction objUi;
    XR_CHECK(objUi.OnDown({0.001f, 0.001f}) == xr::InteractionChange::None);
    XR_CHECK(!objUi.State().pressed);
    XR_CHECK(objUi.OnUp({0.5f, 0.5f}) == xr::InteractionChange::HoverEnter);
    XR_CHECK(objUi.State().clicks == 0);
}

XR_TEST(interaction, leave_cancels_hover_and_press)
{
    xr::OverlayInteraction objUi;
    XR_CHECK(objUi.OnLeave() == xr::InteractionChange::None);
    (void)objUi.OnMove({0.5f, 0.5f});
    XR_CHECK(objUi.OnLeave() == xr::InteractionChange::HoverLeave);
    (void)objUi.OnDown({0.5f, 0.5f});
    XR_CHECK(objUi.OnLeave() == xr::InteractionChange::Release);
    XR_CHECK(!objUi.State().hovered && !objUi.State().pressed);
    XR_CHECK(objUi.State().clicks == 0);
    XR_CHECK(xr::ToString(xr::InteractionChange::Click) == "click");
}

XR_TEST(devices, role_prefers_openvr_role_then_hint_then_controller_type)
{
    XR_CHECK(xr::ResolveRole(1, 2, "right_hand") == xr::DeviceRole::LeftHand);
    XR_CHECK(xr::ResolveRole(2, 0, "") == xr::DeviceRole::RightHand);
    XR_CHECK(xr::ResolveRole(0, 1, "") == xr::DeviceRole::LeftHand);
    XR_CHECK(xr::ResolveRole(0, 0, "vive_tracker_left_wrist") == xr::DeviceRole::LeftHand);
    XR_CHECK(xr::ResolveRole(0, 0, "Driver4VR_LeftHand") == xr::DeviceRole::LeftHand);
    XR_CHECK(xr::ResolveRole(0, 0, "vive_tracker_RIGHT_HAND") == xr::DeviceRole::RightHand);
    XR_CHECK(xr::ResolveRole(0, 0, "vive_tracker_waist") == xr::DeviceRole::Unknown);
    XR_CHECK(xr::ResolveRole(5, 7, "") == xr::DeviceRole::Unknown);
}

XR_TEST(devices, wrist_selection_picks_first_connected_left_hand)
{
    using enum xr::DeviceClass;
    using enum xr::DeviceRole;
    const std::vector<xr::TrackedDeviceInfo> vecDevices{
        Device(1, Controller, RightHand),
        Device(2, Controller, LeftHand, false),
        Device(5, GenericTracker, LeftHand),
        Device(3, Controller, LeftHand),
        Device(4, GenericTracker, Unknown),
    };
    const auto optSelected = xr::SelectWristDevice(vecDevices);
    XR_CHECK(optSelected.has_value());
    XR_CHECK(*optSelected == 3);
}

XR_TEST(devices, wrist_selection_accepts_tracker_and_falls_back_when_none)
{
    using enum xr::DeviceClass;
    using enum xr::DeviceRole;
    const std::vector<xr::TrackedDeviceInfo> vecTrackerOnly{Device(7, GenericTracker, LeftHand)};
    XR_CHECK(xr::SelectWristDevice(vecTrackerOnly) == std::optional<std::uint32_t>{7});

    const std::vector<xr::TrackedDeviceInfo> vecNone{Device(1, Controller, RightHand), Device(2, Controller, LeftHand, false)};
    XR_CHECK(!xr::SelectWristDevice(vecNone).has_value());
    XR_CHECK(!xr::SelectWristDevice({}).has_value());
}

XR_TEST(devices, describe_includes_index_role_and_tracking)
{
    auto objDevice = Device(9, xr::DeviceClass::GenericTracker, xr::DeviceRole::LeftHand);
    objDevice.trackingSystem = "driver4vr";
    objDevice.poseValid = true;
    const std::string strText = xr::Describe(objDevice);
    XR_CHECK(strText.find("#9") != std::string::npos);
    XR_CHECK(strText.find("GenericTracker") != std::string::npos);
    XR_CHECK(strText.find("LeftHand") != std::string::npos);
    XR_CHECK(strText.find("tracking=OK") != std::string::npos);
    XR_CHECK(strText.find("driver4vr") != std::string::npos);
    XR_CHECK(xr::ToString(xr::TrackingState::OutOfRange) == "OutOfRange");
}
