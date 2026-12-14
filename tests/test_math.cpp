#include "test_framework.hpp"

#include "core/core_d3d_context.hpp"
#include "core/core_overlay_math.hpp"

namespace {

constexpr xr::Matrix34 kMatDefaultTransform = xr::StandingTransform(xr::kDefaultPlacement);

static_assert(kMatDefaultTransform[1][3] == xr::kDefaultPlacement.eyeHeightMeters);
static_assert(kMatDefaultTransform[2][3] == -xr::kDefaultPlacement.distanceMeters);
static_assert(xr::OverlayHeightMeters(0.5f, 512, 256) == 0.25f);
static_assert(xr::OverlayHeightMeters(1.0f, 0, 256) == 0.0f);

}

XR_TEST(math, default_placement_matches_spec)
{
    XR_CHECK_NEAR(xr::kDefaultPlacement.widthMeters, 0.5, 1e-6);
    XR_CHECK_NEAR(xr::kDefaultPlacement.distanceMeters, 1.5, 1e-6);
    XR_CHECK(xr::kDefaultPlacement.eyeHeightMeters > 1.0f && xr::kDefaultPlacement.eyeHeightMeters < 2.0f);
}

XR_TEST(math, standing_transform_rotation_is_identity)
{
    const auto matM = xr::StandingTransform({0.75f, 1.7f, 2.0f});
    for (std::size_t nR = 0; nR < 3; ++nR) {
        for (std::size_t nC = 0; nC < 3; ++nC) {
            XR_CHECK_NEAR(matM[nR][nC], nR == nC ? 1.0 : 0.0, 0.0);
        }
    }
}

XR_TEST(math, standing_transform_places_overlay_in_front_at_eye_height)
{
    const auto matM = xr::StandingTransform({0.75f, 1.7f, 2.0f});
    XR_CHECK_NEAR(matM[0][3], 0.0, 0.0);
    XR_CHECK_NEAR(matM[1][3], 1.7, 1e-6);
    XR_CHECK_NEAR(matM[2][3], -2.0, 1e-6);
}

XR_TEST(math, overlay_height_preserves_texture_aspect)
{
    XR_CHECK_NEAR(xr::OverlayHeightMeters(xr::kDefaultPlacement.widthMeters, D3DContext::Width, D3DContext::Height), 0.25, 1e-6);
    XR_CHECK_NEAR(xr::OverlayHeightMeters(2.0f, 1920, 1080), 1.125, 1e-6);
}

XR_TEST(math, wrist_transform_is_a_rotation_facing_out_of_back_of_hand)
{
    const auto matM = xr::WristTransform(xr::kWristPlacement);
    for (std::size_t nA = 0; nA < 3; ++nA) {
        for (std::size_t nB = 0; nB < 3; ++nB) {
            XR_CHECK_NEAR(xr::Dot(xr::Column(matM, nA), xr::Column(matM, nB)), nA == nB ? 1.0 : 0.0, 1e-6);
        }
    }
    const xr::Vec3 vCross = xr::Cross(xr::Column(matM, 0), xr::Column(matM, 1));
    XR_CHECK_NEAR(xr::Dot(vCross, xr::Column(matM, 2)), 1.0, 1e-6);
    XR_CHECK_NEAR(matM[0][2], -1.0, 0.0);
    XR_CHECK_NEAR(matM[2][0], -1.0, 0.0);
    XR_CHECK_NEAR(matM[0][3], -xr::kWristPlacement.outMeters, 1e-6);
    XR_CHECK_NEAR(matM[2][3], xr::kWristPlacement.backMeters, 1e-6);
    XR_CHECK(xr::kWristPlacement.backMeters > 0.05f);
    XR_CHECK(xr::kWristPlacement.widthMeters < xr::kDefaultPlacement.widthMeters);
}

XR_TEST(math, wrist_overlay_faces_eyes_when_checking_watch)
{
    const xr::Matrix34 matLeftHand{{
        {0.0f, 0.0f, -1.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f, 1.2f},
        {0.0f, 1.0f, 0.0f, -0.35f},
    }};
    const xr::Matrix34 matOverlay = xr::Compose(matLeftHand, xr::WristTransform(xr::kWristPlacement));
    const xr::Vec3 vNormal = xr::Column(matOverlay, 2);
    const xr::Vec3 vTextRight = xr::Column(matOverlay, 0);
    const xr::Vec3 vTextUp = xr::Column(matOverlay, 1);
    XR_CHECK(vNormal.y > 0.99f);
    XR_CHECK(vTextRight.x > 0.99f);
    XR_CHECK(vTextUp.z < -0.99f);
    XR_CHECK_NEAR(matOverlay[1][3], 1.2 + xr::kWristPlacement.outMeters, 1e-5);
    XR_CHECK(matOverlay[0][3] < 0.0f);
}

XR_TEST(math, compose_applies_rotation_then_translation)
{
    const xr::Matrix34 matYaw90{{{0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 0.0f, 2.0f}, {-1.0f, 0.0f, 0.0f, 3.0f}}};
    const xr::Matrix34 matOffset{{{1.0f, 0.0f, 0.0f, 0.5f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}}};
    const xr::Matrix34 matR = xr::Compose(matYaw90, matOffset);
    XR_CHECK_NEAR(matR[0][3], 1.0, 1e-6);
    XR_CHECK_NEAR(matR[1][3], 2.0, 1e-6);
    XR_CHECK_NEAR(matR[2][3], 2.5, 1e-6);
    XR_CHECK_NEAR(matR[2][0], -1.0, 1e-6);
}

XR_TEST(math, pointer_ray_uses_negative_z_of_pose)
{
    const xr::Ray objRay = xr::PointerRay(xr::StandingTransform({0.5f, 1.0f, -2.0f}));
    XR_CHECK_NEAR(objRay.origin.y, 1.0, 1e-6);
    XR_CHECK_NEAR(objRay.origin.z, 2.0, 1e-6);
    XR_CHECK_NEAR(objRay.direction.z, -1.0, 1e-6);
}

XR_TEST(math, overlay_intersection_maps_to_top_left_uv)
{
    const xr::Matrix34 matOverlay = xr::StandingTransform(xr::kDefaultPlacement);
    const float fW = 0.5f;
    const float fH = 0.25f;
    const auto fnAim = [&](float fX, float fY) { return xr::Ray{{fX, fY, 0.0f}, {0.0f, 0.0f, -1.0f}}; };

    const auto optCenter = xr::IntersectOverlay(matOverlay, fW, fH, fnAim(0.0f, 1.6f), 5.0f);
    XR_CHECK(optCenter.has_value());
    XR_CHECK_NEAR(optCenter->u, 0.5, 1e-5);
    XR_CHECK_NEAR(optCenter->v, 0.5, 1e-5);
    XR_CHECK_NEAR(optCenter->distance, 1.5, 1e-5);
    XR_CHECK_NEAR(optCenter->point.z, -1.5, 1e-5);

    const auto optTopLeft = xr::IntersectOverlay(matOverlay, fW, fH, fnAim(-0.2f, 1.7f), 5.0f);
    XR_CHECK(optTopLeft.has_value());
    XR_CHECK_NEAR(optTopLeft->u, 0.1, 1e-5);
    XR_CHECK_NEAR(optTopLeft->v, 0.1, 1e-5);

    const auto optBottomRight = xr::IntersectOverlay(matOverlay, fW, fH, fnAim(0.2f, 1.5f), 5.0f);
    XR_CHECK(optBottomRight.has_value());
    XR_CHECK_NEAR(optBottomRight->u, 0.9, 1e-5);
    XR_CHECK_NEAR(optBottomRight->v, 0.9, 1e-5);

    const xr::Ray objAngled{{0.0f, 1.6f, 0.0f}, {0.1f, 0.0f, -1.5f}};
    const auto optSlanted = xr::IntersectOverlay(matOverlay, fW, fH, objAngled, 5.0f);
    XR_CHECK(optSlanted.has_value());
    XR_CHECK_NEAR(optSlanted->u, 0.7, 1e-4);
}

XR_TEST(math, overlay_intersection_rejects_misses)
{
    const xr::Matrix34 matOverlay = xr::StandingTransform(xr::kDefaultPlacement);
    XR_CHECK(!xr::IntersectOverlay(matOverlay, 0.5f, 0.25f, {{0.3f, 1.6f, 0.0f}, {0.0f, 0.0f, -1.0f}}, 5.0f));
    XR_CHECK(!xr::IntersectOverlay(matOverlay, 0.5f, 0.25f, {{0.0f, 1.6f, 0.0f}, {0.0f, 0.0f, 1.0f}}, 5.0f));
    XR_CHECK(!xr::IntersectOverlay(matOverlay, 0.5f, 0.25f, {{0.0f, 1.6f, 0.0f}, {1.0f, 0.0f, 0.0f}}, 5.0f));
    XR_CHECK(!xr::IntersectOverlay(matOverlay, 0.5f, 0.25f, {{0.0f, 1.6f, 0.0f}, {0.0f, 0.0f, -1.0f}}, 1.0f));
    XR_CHECK(xr::IntersectOverlay(matOverlay, 0.5f, 0.25f, {{0.0f, 1.6f, -3.0f}, {0.0f, 0.0f, 1.0f}}, 5.0f).has_value());
}

XR_TEST(math, intersection_on_wrist_overlay_round_trips_uv)
{
    const xr::Matrix34 matLeftHand{{
        {0.0f, 0.0f, -1.0f, 0.1f},
        {-1.0f, 0.0f, 0.0f, 1.2f},
        {0.0f, 1.0f, 0.0f, -0.35f},
    }};
    const xr::Matrix34 matOverlay = xr::Compose(matLeftHand, xr::WristTransform(xr::kWristPlacement));
    const float fW = xr::kWristPlacement.widthMeters;
    const float fH = xr::OverlayHeightMeters(fW, 512, 256);
    const xr::Vec3 vTarget = xr::Column(matOverlay, 3) + xr::Column(matOverlay, 0) * (fW * 0.25f) + xr::Column(matOverlay, 1) * (fH * 0.25f);
    const xr::Vec3 vFrom{vTarget.x + 0.05f, vTarget.y + 0.3f, vTarget.z + 0.1f};
    const auto optHit = xr::IntersectOverlay(matOverlay, fW, fH, {vFrom, vTarget - vFrom}, 5.0f);
    XR_CHECK(optHit.has_value());
    XR_CHECK_NEAR(optHit->u, 0.75, 1e-4);
    XR_CHECK_NEAR(optHit->v, 0.25, 1e-4);

    const xr::Matrix34 matCursor = xr::CursorPose(matOverlay, optHit->point, 0.003f);
    XR_CHECK_NEAR(matCursor[1][3], optHit->point.y + 0.003, 1e-5);
    XR_CHECK_NEAR(matCursor[0][0], matOverlay[0][0], 0.0);
}

XR_TEST(math, fit_rect_letterboxes_and_centers)
{
    const xr::Rect rcWide = xr::FitRect(1000.0f, 400.0f, 512.0f, 256.0f, 1.0f);
    XR_CHECK_NEAR(rcWide.height, 400.0, 1e-4);
    XR_CHECK_NEAR(rcWide.width, 800.0, 1e-4);
    XR_CHECK_NEAR(rcWide.x, 100.0, 1e-4);
    XR_CHECK_NEAR(rcWide.y, 0.0, 1e-4);

    const xr::Rect rcTall = xr::FitRect(400.0f, 1000.0f, 512.0f, 256.0f, 0.5f);
    XR_CHECK_NEAR(rcTall.width, 200.0, 1e-4);
    XR_CHECK_NEAR(rcTall.height, 100.0, 1e-4);
    XR_CHECK_NEAR(rcTall.x, 100.0, 1e-4);
    XR_CHECK_NEAR(rcTall.y, 450.0, 1e-4);

    const xr::Rect rcEmpty = xr::FitRect(0.0f, 100.0f, 512.0f, 256.0f, 1.0f);
    XR_CHECK(rcEmpty.width == 0.0f && rcEmpty.height == 0.0f);
}

XR_TEST(math, recenter_places_overlay_ahead_of_headset_yaw_only)
{
    xr::Matrix34 matHmd{{
        {1.0f, 0.0f, 0.0f, 0.5f},
        {0.0f, 1.0f, 0.0f, 1.7f},
        {0.0f, 0.0f, 1.0f, 2.0f},
    }};
    auto matM = xr::RecenteredTransform(matHmd, 1.5f);
    XR_CHECK_NEAR(matM[0][3], 0.5, 1e-5);
    XR_CHECK_NEAR(matM[1][3], 1.7, 1e-5);
    XR_CHECK_NEAR(matM[2][3], 0.5, 1e-5);
    XR_CHECK_NEAR(matM[2][2], 1.0, 1e-5);

    const float fC = 0.70710678f;
    xr::Matrix34 matTurned{{
        {fC, 0.0f, fC, 0.0f},
        {0.0f, 1.0f, 0.0f, 1.6f},
        {-fC, 0.0f, fC, 0.0f},
    }};
    matM = xr::RecenteredTransform(matTurned, 2.0f);
    XR_CHECK_NEAR(matM[0][3], -2.0 * fC, 1e-4);
    XR_CHECK_NEAR(matM[2][3], -2.0 * fC, 1e-4);
    XR_CHECK_NEAR(matM[1][1], 1.0, 0.0);
    XR_CHECK_NEAR(matM[0][2] * matM[0][2] + matM[2][2] * matM[2][2], 1.0, 1e-5);

    xr::Matrix34 matLookingDown{{
        {1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f, 1.6f},
        {0.0f, -1.0f, 0.0f, 0.0f},
    }};
    matM = xr::RecenteredTransform(matLookingDown, 1.0f);
    XR_CHECK_NEAR(matM[2][3], -1.0, 1e-5);
}

XR_TEST(math, facing_check_uses_overlay_front_side)
{
    const xr::Matrix34 matOverlay = xr::StandingTransform(xr::kDefaultPlacement);
    XR_CHECK(xr::IsFacing(matOverlay, {0.0f, 1.6f, 0.0f}, xr::kFacingThreshold));
    XR_CHECK(xr::IsFacing(matOverlay, {0.5f, 1.9f, -0.5f}, xr::kFacingThreshold));
    XR_CHECK(!xr::IsFacing(matOverlay, {0.0f, 1.6f, -3.0f}, xr::kFacingThreshold));
    XR_CHECK(!xr::IsFacing(matOverlay, {3.0f, 1.6f, -1.4f}, xr::kFacingThreshold));
    XR_CHECK(!xr::IsFacing(matOverlay, {0.0f, 1.6f, -1.5f}, xr::kFacingThreshold));
}

XR_TEST(math, fade_moves_at_fixed_rate_and_clamps)
{
    float fA = 0.0f;
    for (int iIndex = 0; iIndex < 5; ++iIndex) {
        fA = xr::StepFade(fA, true, 0.025f, 0.25f);
    }
    XR_CHECK_NEAR(fA, 0.5, 1e-5);
    for (int iIndex = 0; iIndex < 10; ++iIndex) {
        fA = xr::StepFade(fA, true, 0.025f, 0.25f);
    }
    XR_CHECK_NEAR(fA, 1.0, 0.0);
    fA = xr::StepFade(fA, false, 0.125f, 0.25f);
    XR_CHECK_NEAR(fA, 0.5, 1e-5);
    fA = xr::StepFade(fA, false, 1.0f, 0.25f);
    XR_CHECK_NEAR(fA, 0.0, 0.0);
    XR_CHECK_NEAR(xr::StepFade(0.3f, true, 0.0f, 0.25f), 0.3, 1e-6);
}
