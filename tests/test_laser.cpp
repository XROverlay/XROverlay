#include "test_framework.hpp"
#include "test_support.hpp"

#include "core/core_cursor_texture.hpp"
#include "core/core_d3d_context.hpp"
#include "core/core_laser_pointer.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#ifndef XROVERLAY_SOURCE_DIR
#error "XROVERLAY_SOURCE_DIR must be defined"
#endif

namespace {

struct Recorder final : xr::PointerSink {
    std::vector<std::string> m_vecLog;

    void PointerMove(xr::Uv uvUv) override { m_vecLog.push_back(Format("move", uvUv)); }
    void PointerDown(xr::Uv uvUv) override { m_vecLog.push_back(Format("down", uvUv)); }
    void PointerUp(xr::Uv uvUv) override { m_vecLog.push_back(Format("up", uvUv)); }
    void PointerLeave() override { m_vecLog.push_back("leave"); }

    static std::string Format(const char* pchWhat, xr::Uv uvUv)
    {
        std::ostringstream objOut;
        objOut << pchWhat << ' ' << static_cast<int>(uvUv.u * 100.0f + 0.5f) << ',' << static_cast<int>(uvUv.v * 100.0f + 0.5f);
        return objOut.str();
    }

    std::vector<std::string> Take()
    {
        std::vector<std::string> vecOut;
        vecOut.swap(m_vecLog);
        return vecOut;
    }
};

xr::LaserFrame Aim(xr::Hand eHand, float fU, float fV, bool bTrigger)
{
    xr::LaserFrame objFrame;
    objFrame[eHand] = {true, true, {fU, fV}, bTrigger};
    return objFrame;
}

std::string ReadText(const std::filesystem::path& objPath)
{
    std::ifstream objFile(objPath, std::ios::binary);
    return {std::istreambuf_iterator<char>(objFile), std::istreambuf_iterator<char>()};
}

using Log = std::vector<std::string>;

}

XR_TEST(laser, hover_then_trigger_click_produces_down_and_up)
{
    Recorder objSink;
    xr::LaserPointer objLaser(objSink);

    xr::LaserOutput objOut = objLaser.Update(Aim(xr::Hand::Right, 0.25f, 0.5f, false));
    XR_CHECK(objOut.activeHand == xr::Hand::Right && objOut.activeChanged && objOut.cursor.has_value());
    XR_CHECK(objSink.Take() == Log{"move 25,50"});

    objOut = objLaser.Update(Aim(xr::Hand::Right, 0.25f, 0.5f, false));
    XR_CHECK(objSink.Take().empty());
    XR_CHECK(!objOut.activeChanged);

    objOut = objLaser.Update(Aim(xr::Hand::Right, 0.25f, 0.5f, true));
    XR_CHECK(objOut.pressed);
    XR_CHECK(objSink.Take() == Log{"down 25,50"});

    objOut = objLaser.Update(Aim(xr::Hand::Right, 0.25f, 0.5f, true));
    XR_CHECK(!objOut.pressed && objSink.Take().empty());

    objOut = objLaser.Update(Aim(xr::Hand::Right, 0.26f, 0.5f, false));
    XR_CHECK(objOut.released);
    XR_CHECK(objSink.Take() == (Log{"move 26,50", "up 26,50"}));
    XR_CHECK(objLaser.Hovering() && !objLaser.Pressed());
}

XR_TEST(laser, holding_trigger_before_aiming_does_not_click)
{
    Recorder objSink;
    xr::LaserPointer objLaser(objSink);
    xr::LaserFrame objHeld;
    objHeld[xr::Hand::Right] = {true, false, {-1.0f, -1.0f}, true};
    objLaser.Update(objHeld);
    objLaser.Update(Aim(xr::Hand::Right, 0.5f, 0.5f, true));
    XR_CHECK(objSink.Take() == Log{"move 50,50"});
    XR_CHECK(!objLaser.Pressed());
    objLaser.Update(Aim(xr::Hand::Right, 0.5f, 0.5f, false));
    objLaser.Update(Aim(xr::Hand::Right, 0.5f, 0.5f, true));
    XR_CHECK(objSink.Take() == Log{"down 50,50"});
}

XR_TEST(laser, drag_keeps_capture_when_ray_leaves_overlay)
{
    Recorder objSink;
    xr::LaserPointer objLaser(objSink);
    objLaser.Update(Aim(xr::Hand::Right, 0.4f, 0.5f, false));
    objLaser.Update(Aim(xr::Hand::Right, 0.4f, 0.5f, true));
    objSink.Take();

    objLaser.Update(Aim(xr::Hand::Right, 0.6f, 0.5f, true));
    XR_CHECK(objSink.Take() == Log{"move 60,50"});

    xr::LaserFrame objOff;
    objOff[xr::Hand::Right] = {true, false, {-1.0f, -1.0f}, true};
    const xr::LaserOutput objStill = objLaser.Update(objOff);
    XR_CHECK(objSink.Take().empty());
    XR_CHECK(objLaser.Pressed());
    XR_CHECK(!objStill.cursor.has_value());

    objOff[xr::Hand::Right].trigger = false;
    const xr::LaserOutput objReleased = objLaser.Update(objOff);
    XR_CHECK(objReleased.released);
    XR_CHECK(objSink.Take() == (Log{"up 60,50", "leave"}));
    XR_CHECK(!objLaser.ActiveHand().has_value());
}

XR_TEST(laser, leaving_overlay_sends_leave_once)
{
    Recorder objSink;
    xr::LaserPointer objLaser(objSink);
    objLaser.Update(Aim(xr::Hand::Right, 0.5f, 0.5f, false));
    objSink.Take();
    xr::LaserFrame objNone;
    const xr::LaserOutput objOut = objLaser.Update(objNone);
    XR_CHECK(objOut.activeChanged && !objOut.activeHand);
    objLaser.Update(objNone);
    XR_CHECK(objSink.Take() == Log{"leave"});
}

XR_TEST(laser, losing_tracking_mid_press_releases)
{
    Recorder objSink;
    xr::LaserPointer objLaser(objSink);
    objLaser.Update(Aim(xr::Hand::Right, 0.5f, 0.5f, false));
    objLaser.Update(Aim(xr::Hand::Right, 0.5f, 0.5f, true));
    objSink.Take();
    xr::LaserFrame objLost;
    objLost[xr::Hand::Right].trigger = true;
    objLaser.Update(objLost);
    XR_CHECK(objSink.Take() == (Log{"up 50,50", "leave"}));
    XR_CHECK(!objLaser.Pressed());
}

XR_TEST(laser, trigger_on_other_hand_takes_over_pointer)
{
    Recorder objSink;
    xr::LaserPointer objLaser(objSink);
    xr::LaserFrame objBoth;
    objBoth[xr::Hand::Left] = {true, true, {0.1f, 0.1f}, false};
    objBoth[xr::Hand::Right] = {true, true, {0.9f, 0.9f}, false};
    XR_CHECK(objLaser.Update(objBoth).activeHand == xr::Hand::Right);
    XR_CHECK(objSink.Take() == Log{"move 90,90"});

    objBoth[xr::Hand::Left].trigger = true;
    const xr::LaserOutput objOut = objLaser.Update(objBoth);
    XR_CHECK(objOut.activeHand == xr::Hand::Left && objOut.pressed && objOut.activeChanged);
    XR_CHECK(objSink.Take() == (Log{"move 10,10", "down 10,10"}));

    objBoth[xr::Hand::Right].trigger = true;
    const xr::LaserOutput objSecond = objLaser.Update(objBoth);
    XR_CHECK(objSecond.activeHand == xr::Hand::Right && objSecond.pressed);
    XR_CHECK(objSink.Take() == (Log{"up 10,10", "move 90,90", "down 90,90"}));
}

XR_TEST(laser, disallowed_hand_is_ignored)
{
    Recorder objSink;
    xr::LaserPointer objLaser(objSink);
    objLaser.SetAllowedHands(false, true);
    XR_CHECK(!objLaser.Update(Aim(xr::Hand::Left, 0.5f, 0.5f, true)).activeHand);
    XR_CHECK(objSink.Take().empty());
    XR_CHECK(objLaser.Update(Aim(xr::Hand::Right, 0.5f, 0.5f, false)).activeHand == xr::Hand::Right);
}

XR_TEST(laser, reset_releases_and_leaves)
{
    Recorder objSink;
    xr::LaserPointer objLaser(objSink);
    objLaser.Update(Aim(xr::Hand::Right, 0.3f, 0.3f, false));
    objLaser.Update(Aim(xr::Hand::Right, 0.3f, 0.3f, true));
    objSink.Take();
    objLaser.Reset();
    XR_CHECK(objSink.Take() == (Log{"up 30,30", "leave"}));
    objLaser.Reset();
    XR_CHECK(objSink.Take().empty());
}

XR_TEST(laser, action_manifest_binds_trigger_click_for_common_controllers)
{
    const std::filesystem::path objDir = std::filesystem::path{XROVERLAY_SOURCE_DIR} / "assets" / "input";
    const std::string strManifest = ReadText(objDir / "actions.json");
    XR_CHECK(strManifest.find("\"/actions/xroverlay/in/click\"") != std::string::npos);
    XR_CHECK(strManifest.find("\"/actions/xroverlay/in/pointer\"") != std::string::npos);
    XR_CHECK(strManifest.find("\"/actions/xroverlay/out/haptic\"") != std::string::npos);
    for (const char* pchType : {"knuckles", "oculus_touch", "vive_controller", "holographic_controller", "generic"}) {
        const std::string strFile = std::string{"bindings_"} + pchType + ".json";
        XR_CHECK(strManifest.find(strFile) != std::string::npos);
        const std::string strBinding = ReadText(objDir / strFile);
        XR_CHECK(!strBinding.empty());
        XR_CHECK(strBinding.find(std::string{"\"controller_type\": \""} + pchType + "\"") != std::string::npos);
        for (const char* pchHand : {"left", "right"}) {
            XR_CHECK(strBinding.find(std::string{"/user/hand/"} + pchHand + "/input/trigger") != std::string::npos);
            XR_CHECK(strBinding.find(std::string{"/user/hand/"} + pchHand + "/pose/tip") != std::string::npos);
        }
        XR_CHECK(strBinding.find("\"click\"") != std::string::npos);
        XR_CHECK(strBinding.find("\"mode\": \"trigger\"") != std::string::npos);
    }
}

XR_TEST(render, cursor_texture_is_opaque_dot_with_transparent_corners)
{
    const D3DContext objD3d;
    const auto pTexture = CreateCursorTexture(objD3d.Device(), objD3d.Context());
    const xrtest::Image objImage = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), pTexture.Get());
    XR_CHECK(objImage.m_uWidth == kCursorTextureSize && objImage.m_uHeight == kCursorTextureSize);
    const xrtest::Pixel& objCenter = objImage.At(32, 32);
    XR_CHECK(objCenter.m_uA > 230 && objCenter.m_uR > 220 && objCenter.m_uG > 220 && objCenter.m_uB > 220);
    const xrtest::Pixel& objRing = objImage.At(32, 9);
    XR_CHECK(objRing.m_uA > 180 && objRing.m_uR < 60);
    XR_CHECK(objImage.At(0, 0).m_uA == 0);
    XR_CHECK(objImage.At(63, 63).m_uA == 0);
}
