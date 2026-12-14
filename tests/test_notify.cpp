#include "test_framework.hpp"
#include "test_support.hpp"

#include "core/core_d3d_context.hpp"
#include "core/core_render_target.hpp"
#include "media/media_controller.hpp"
#include "notify/notify_json.hpp"
#include "notify/notify_notification.hpp"
#include "notify/notify_notification_server.hpp"
#include "notify/notify_toast_queue.hpp"
#include "ui/ui_host.hpp"

#include <array>
#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <winsock2.h>
#include <ws2tcpip.h>

#ifndef XROVERLAY_SOURCE_DIR
#error "XROVERLAY_SOURCE_DIR must be defined"
#endif

namespace {

void SendUdp(unsigned short uPort, std::string_view svPayload)
{
    const SOCKET sockS = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in objAddr{};
    objAddr.sin_family = AF_INET;
    objAddr.sin_port = htons(uPort);
    objAddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(sockS, svPayload.data(), static_cast<int>(svPayload.size()), 0, reinterpret_cast<const sockaddr*>(&objAddr), sizeof(objAddr));
    closesocket(sockS);
}

notify::Notification Make(std::string strTitle, float fSeconds)
{
    notify::Notification objN;
    objN.title = std::move(strTitle);
    objN.seconds = fSeconds;
    return objN;
}

void Run(notify::ToastQueue& objQ, float fSeconds)
{
    for (float fT = 0.0f; fT < fSeconds - 1e-4f; fT += 0.01f) {
        objQ.Update(0.01f);
    }
}

}

XR_TEST(notify, json_parses_nested_values_and_escapes)
{
    const auto objR = json::Parse(R"( {"a": [1, 2.5, -3e2], "b": {"c": true, "d": null}, "s": "q\"\\\/\n\u00e9\ud83d\ude00"} )");
    XR_CHECK(objR.value.has_value());
    const json::Object& mapO = *objR.value->AsObject();
    const json::Array& vecA = *json::Find(mapO, "a")->AsArray();
    XR_CHECK(vecA.size() == 3);
    XR_CHECK_NEAR(*vecA[2].AsNumber(), -300.0, 0.0);
    XR_CHECK(*json::Find(*json::Find(mapO, "b")->AsObject(), "c")->AsBool());
    XR_CHECK(*json::Find(mapO, "s")->AsString() == "q\"\\/\n\xC3\xA9\xF0\x9F\x98\x80");
    XR_CHECK(json::Find(mapO, "missing") == nullptr);
}

XR_TEST(notify, json_rejects_malformed_input)
{
    for (const char* pchBad : {"", "{", "{\"a\" 1}", "{\"a\":1,}", "[1 2]", "\"open", "tru", "{\"a\":1} x", "01x", "\"\\q\"", "\"a\nb\""}) {
        const auto objR = json::Parse(pchBad);
        XR_CHECK(!objR.value.has_value());
        XR_CHECK(!objR.error.empty());
    }
    XR_CHECK(!json::Parse(std::string(40, '[') + std::string(40, ']')).value.has_value());
    XR_CHECK(json::Parse(std::string(20, '[') + std::string(20, ']')).value.has_value());
}

XR_TEST(notify, decode_accepts_aliases_and_clamps_timeout)
{
    const auto objA = notify::Decode(R"({"title":"  Hello  ","content":"Line\r\ntwo","source":"Discord","timeout":120})");
    XR_CHECK(objA.notification.has_value());
    XR_CHECK(objA.notification->title == "Hello");
    XR_CHECK(objA.notification->body == "Line \ntwo");
    XR_CHECK(objA.notification->source == "Discord");
    XR_CHECK_NEAR(objA.notification->seconds, notify::kMaxSeconds, 0.0);

    const auto objXs = notify::Decode(R"({"messageType":1,"title":"XS","content":"compat","timeout":0.2,"height":175})");
    XR_CHECK(objXs.notification && objXs.notification->body == "compat");
    XR_CHECK_NEAR(objXs.notification->seconds, notify::kMinSeconds, 0.0);

    const auto objBodyOnly = notify::Decode(R"({"message":"just a body"})");
    XR_CHECK(objBodyOnly.notification && objBodyOnly.notification->title.empty());
    XR_CHECK_NEAR(objBodyOnly.notification->seconds, notify::kDefaultSeconds, 0.0);

    XR_CHECK(!notify::Decode(R"({"title":"   "})").notification);
    XR_CHECK(!notify::Decode(R"(["title"])").notification);
    XR_CHECK(notify::Decode("not json").error.find("invalid JSON") == 0);
}

XR_TEST(notify, truncation_keeps_utf8_valid)
{
    XR_CHECK(notify::TruncateUtf8("short", 10) == "short");
    const std::string strAccents = "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9";
    const std::string strCut = notify::TruncateUtf8(strAccents, 6);
    XR_CHECK(strCut == "\xC3\xA9...");
    const auto objLong = notify::Decode("{\"title\":\"" + std::string(500, 'x') + "\"}");
    XR_CHECK(objLong.notification && objLong.notification->title.size() <= 160);
}

XR_TEST(notify, udp_server_receives_and_reports_bad_datagrams)
{
    std::vector<std::string> vecErrors;
    const std::array<unsigned short, 1> rgPorts{0};
    notify::NotificationServer objServer(rgPorts, [&](const std::string& strE) { vecErrors.push_back(strE); });
    const auto vecBound = objServer.BoundPorts();
    XR_CHECK(vecBound.size() == 1 && vecBound[0] != 0);

    SendUdp(vecBound[0], R"({"title":"Build done","content":"93 tests passed","source":"CI"})");
    SendUdp(vecBound[0], "{broken");
    std::vector<notify::Notification> vecGot;
    for (int iIndex = 0; iIndex < 100 && (vecGot.empty() || vecErrors.empty()); ++iIndex) {
        for (notify::Notification& objN : objServer.Poll()) {
            vecGot.push_back(std::move(objN));
        }
        Sleep(5);
    }
    XR_CHECK(vecGot.size() == 1);
    XR_CHECK(vecGot[0].title == "Build done" && vecGot[0].source == "CI");
    XR_CHECK(vecErrors.size() == 1 && vecErrors[0].find("invalid JSON") != std::string::npos);
    XR_CHECK(objServer.Poll().empty());

    std::vector<std::string> vecClashErrors;
    const std::array<unsigned short, 1> rgSame{vecBound[0]};
    notify::NotificationServer objClash(rgSame, [&](const std::string& strE) { vecClashErrors.push_back(strE); });
    XR_CHECK(objClash.BoundPorts().empty());
    XR_CHECK(vecClashErrors.size() == 1);
}

XR_TEST(toast, queue_fades_in_holds_and_fades_out)
{
    notify::ToastQueue objQ;
    XR_CHECK(objQ.Idle() && !objQ.Update(0.01f));
    objQ.Push(Make("A", 2.0f));
    XR_CHECK(objQ.Update(0.01f));
    XR_CHECK(objQ.Current() && objQ.Current()->title == "A");
    XR_CHECK_NEAR(objQ.Alpha(), 0.0, 0.0);
    Run(objQ, 0.125f);
    XR_CHECK_NEAR(objQ.Alpha(), 0.5, 0.05);
    Run(objQ, 0.5f);
    XR_CHECK_NEAR(objQ.Alpha(), 1.0, 0.0);
    Run(objQ, 1.5f);
    XR_CHECK(objQ.Alpha() < 1.0f);
    Run(objQ, 0.3f);
    XR_CHECK(!objQ.Current());
    XR_CHECK(objQ.Idle());
}

XR_TEST(toast, queued_toasts_shorten_current_and_drop_oldest)
{
    notify::ToastQueue objQ;
    objQ.Push(Make("A", 10.0f));
    objQ.Update(0.01f);
    objQ.Push(Make("B", 10.0f));
    Run(objQ, 0.9f);
    XR_CHECK(objQ.Current()->title == "A" && objQ.Alpha() > 0.99f);
    Run(objQ, 0.4f);
    XR_CHECK(objQ.Current() && objQ.Current()->title == "B");

    for (int iIndex = 0; iIndex < 20; ++iIndex) {
        objQ.Push(Make("N" + std::to_string(iIndex), 2.0f));
    }
    XR_CHECK(objQ.Pending() == notify::ToastQueue::kMaxPending);
    Run(objQ, 1.3f);
    XR_CHECK(objQ.Current() && objQ.Current()->title == "N4");
}

XR_TEST(toast, toast_layout_renders_into_offscreen_target)
{
    const D3DContext objD3d;
    const OffscreenTarget objTarget(objD3d.Device(), objD3d.Context(), 512, 128);
    UiHost::Options objOptions;
    objOptions.log = false;
    objOptions.liveClock = false;
    UiHost objHost(objTarget.Target(), std::filesystem::path{XROVERLAY_SOURCE_DIR} / "assets" / "layouts" / "toast.xrui", objOptions);
    XR_CHECK(objHost.Document().HasContent());
    XR_CHECK(objHost.Document().Width() == 512.0f && objHost.Document().Height() == 128.0f);
    objHost.Document().SetVariable("toast_title", std::string{"Build finished"});
    objHost.Document().SetVariable("toast_body", std::string{"All 14 suites passed"});
    objHost.Document().SetVariable("toast_source", std::string{"CI"});
    XR_CHECK(objHost.Tick());

    const xrtest::Image objImage = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), objTarget.Texture());
    xrtest::WritePng(std::filesystem::path{XROVERLAY_PREVIEW_PNG}.replace_filename("test_toast.png"), objImage);
    XR_CHECK(objImage.m_uWidth == 512 && objImage.m_uHeight == 128);
    XR_CHECK(objImage.At(0, 0).m_uA == 0 && objImage.At(511, 127).m_uA == 0);

    const ui::Widget& objBar = *objHost.Document().FindById("toast_icon");
    const xrtest::Pixel& objBlue = objImage.At(static_cast<std::uint32_t>(objBar.rect.x + objBar.rect.width * 0.5f),
                                         static_cast<std::uint32_t>(objBar.rect.y + objBar.rect.height * 0.5f));
    XR_CHECK(objBlue.m_uB > objBlue.m_uR + 80);

    const ui::Widget& objTitle = *objHost.Document().FindById("toast_title");
    int iWhite = 0;
    for (std::uint32_t uY = static_cast<std::uint32_t>(objTitle.rect.y); uY < static_cast<std::uint32_t>(objTitle.rect.y + objTitle.rect.height); ++uY) {
        for (std::uint32_t uX = static_cast<std::uint32_t>(objTitle.rect.x); uX < static_cast<std::uint32_t>(objTitle.rect.x + objTitle.rect.width); ++uX) {
            const xrtest::Pixel& objP = objImage.At(uX, uY);
            iWhite += (objP.m_uR > 200 && objP.m_uG > 200 && objP.m_uB > 200) ? 1 : 0;
        }
    }
    XR_CHECK(iWhite > 60);
    XR_CHECK(objHost.Document().FindById("toast_body")->rect.y > objTitle.rect.y);
}

XR_TEST(media, labels_describe_state)
{
    const media::Labels objNone = media::MakeLabels({});
    XR_CHECK(objNone.title == "Nothing playing" && objNone.artist.empty() && objNone.playButton == "Play");

    media::MediaState objPlaying{true, true, "Song", "Artist", "Spotify.exe"};
    const media::Labels objP = media::MakeLabels(objPlaying);
    XR_CHECK(objP.title == "Song" && objP.artist == "Artist" && objP.playButton == "Pause");

    objPlaying.title.clear();
    objPlaying.playing = false;
    const media::Labels objUntitled = media::MakeLabels(objPlaying);
    XR_CHECK(objUntitled.title == "Spotify.exe" && objUntitled.playButton == "Play");
}

XR_TEST(media, actions_map_to_commands)
{
    media::Command eC{};
    XR_CHECK(media::ParseAction("media_toggle", eC) && eC == media::Command::TogglePlay);
    XR_CHECK(media::ParseAction("media_next", eC) && eC == media::Command::Next);
    XR_CHECK(media::ParseAction("media_prev", eC) && eC == media::Command::Previous);
    XR_CHECK(!media::ParseAction("recenter", eC));
}

XR_TEST(media, controller_starts_and_stops_promptly)
{
    const auto tpStart = std::chrono::steady_clock::now();
    {
        media::MediaController objController;
        const media::MediaState objState = objController.Snapshot();
        XR_CHECK(objState.available || objState.title.empty());
    }
    XR_CHECK(std::chrono::steady_clock::now() - tpStart < std::chrono::seconds(5));
}
