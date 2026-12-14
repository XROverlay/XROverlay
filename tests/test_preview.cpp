#include "test_framework.hpp"
#include "test_support.hpp"

#include "core/core_d3d_context.hpp"
#include "core/core_interaction.hpp"
#include "preview/preview_window.hpp"

#include <filesystem>

#include <windows.h>

using Microsoft::WRL::ComPtr;

namespace {

constexpr int kIClientWidth = 800;
constexpr int kIClientHeight = 500;

PreviewWindow::Options HiddenOptions()
{
    PreviewWindow::Options objOptions;
    objOptions.clientWidth = kIClientWidth;
    objOptions.clientHeight = kIClientHeight;
    objOptions.visible = false;
    return objOptions;
}

LPARAM ClientPoint(float fX, float fY)
{
    return MAKELPARAM(static_cast<int>(fX), static_cast<int>(fY));
}

}

XR_TEST(preview, window_and_swap_chain_share_overlay_device)
{
    const D3DContext objD3d;
    xr::OverlayInteraction objInteraction;
    const PreviewWindow objWindow(objD3d, objInteraction, HiddenOptions());
    XR_CHECK(objWindow.Handle() != nullptr);
    XR_CHECK(objWindow.SwapChain() != nullptr);

    ComPtr<ID3D11Device> pSwapDevice;
    XR_CHECK(SUCCEEDED(objWindow.SwapChain()->GetDevice(IID_PPV_ARGS(&pSwapDevice))));
    XR_CHECK(pSwapDevice.Get() == objD3d.Device());

    DXGI_SWAP_CHAIN_DESC1 objDesc{};
    XR_CHECK(SUCCEEDED(objWindow.SwapChain()->GetDesc1(&objDesc)));
    XR_CHECK(objDesc.Width == kIClientWidth && objDesc.Height == kIClientHeight);
    XR_CHECK(objDesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM);
}

XR_TEST(preview, composite_shows_checkerboard_and_blended_card)
{
    const D3DContext objD3d;
    xr::OverlayInteraction objInteraction;
    PreviewWindow objWindow(objD3d, objInteraction, HiddenOptions());
    objWindow.Draw();

    ComPtr<ID3D11Texture2D> pBackBuffer;
    XR_CHECK(SUCCEEDED(objWindow.SwapChain()->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer))));
    const xrtest::Image objImage = xrtest::ReadBack(objD3d.Device(), objD3d.Context(), pBackBuffer.Get());
    xrtest::WritePng(std::filesystem::path{XROVERLAY_PREVIEW_PNG}.replace_filename("test_preview_window.png"), objImage);

    const xrtest::Pixel& objLight = objImage.At(20, 4);
    const xrtest::Pixel& objDark = objImage.At(4, 4);
    XR_CHECK(objLight.m_uA == 255 && objDark.m_uA == 255);
    XR_CHECK(objLight.m_uR > objDark.m_uR + 10);
    XR_CHECK(objLight.m_uR < 60 && objDark.m_uR > 15);

    const xr::Rect rcRect = objWindow.OverlayRect();
    XR_CHECK(rcRect.width > 0.0f && rcRect.height > 0.0f);
    XR_CHECK(rcRect.width / rcRect.height > 1.99f && rcRect.width / rcRect.height < 2.01f);

    const auto uCx = static_cast<std::uint32_t>(rcRect.x + rcRect.width * 0.06f);
    const auto uCy = static_cast<std::uint32_t>(rcRect.y + rcRect.height * 0.5f);
    const xrtest::Pixel& objCard = objImage.At(uCx, uCy);
    XR_CHECK(objCard.m_uR < 30 && objCard.m_uG < 30 && objCard.m_uB < 35);

    const auto uCornerX = static_cast<std::uint32_t>(rcRect.x + 2.0f);
    const auto uCornerY = static_cast<std::uint32_t>(rcRect.y + 2.0f);
    const xrtest::Pixel& objCorner = objImage.At(uCornerX, uCornerY);
    XR_CHECK(objCorner.m_uR >= 20 && objCorner.m_uR <= 45);

    int iWhite = 0;
    for (std::uint32_t uY = static_cast<std::uint32_t>(rcRect.y); uY < static_cast<std::uint32_t>(rcRect.y + rcRect.height); ++uY) {
        for (std::uint32_t uX = static_cast<std::uint32_t>(rcRect.x); uX < static_cast<std::uint32_t>(rcRect.x + rcRect.width); ++uX) {
            const xrtest::Pixel& objP = objImage.At(uX, uY);
            iWhite += (objP.m_uR > 220 && objP.m_uG > 220 && objP.m_uB > 220) ? 1 : 0;
        }
    }
    XR_CHECK(iWhite > 300);
}

XR_TEST(preview, mouse_messages_drive_interaction_in_uv_space)
{
    const D3DContext objD3d;
    xr::OverlayInteraction objInteraction;
    PreviewWindow objWindow(objD3d, objInteraction, HiddenOptions());
    const xr::Rect rcRect = objWindow.OverlayRect();
    const float fCenterX = rcRect.x + rcRect.width * 0.5f;
    const float fCenterY = rcRect.y + rcRect.height * 0.5f;

    SendMessageW(objWindow.Handle(), WM_MOUSEMOVE, 0, ClientPoint(fCenterX, fCenterY));
    XR_CHECK(objInteraction.State().hovered);
    XR_CHECK_NEAR(objInteraction.State().cursor.u, 0.5, 0.01);
    XR_CHECK_NEAR(objInteraction.State().cursor.v, 0.5, 0.01);

    SendMessageW(objWindow.Handle(), WM_LBUTTONDOWN, MK_LBUTTON, ClientPoint(fCenterX, fCenterY));
    XR_CHECK(objInteraction.State().pressed);
    SendMessageW(objWindow.Handle(), WM_LBUTTONUP, 0, ClientPoint(fCenterX, fCenterY));
    XR_CHECK(!objInteraction.State().pressed);
    XR_CHECK(objInteraction.State().clicks == 1);

    SendMessageW(objWindow.Handle(), WM_MOUSEMOVE, 0, ClientPoint(rcRect.x + rcRect.width * 0.25f, rcRect.y + rcRect.height * 0.75f));
    XR_CHECK_NEAR(objInteraction.State().cursor.u, 0.25, 0.01);
    XR_CHECK_NEAR(objInteraction.State().cursor.v, 0.75, 0.01);

    SendMessageW(objWindow.Handle(), WM_MOUSEMOVE, 0, ClientPoint(2.0f, 2.0f));
    XR_CHECK(!objInteraction.State().hovered);
    XR_CHECK(objInteraction.State().cursor.u < 0.0f);

    SendMessageW(objWindow.Handle(), WM_LBUTTONDOWN, MK_LBUTTON, ClientPoint(2.0f, 2.0f));
    SendMessageW(objWindow.Handle(), WM_LBUTTONUP, 0, ClientPoint(2.0f, 2.0f));
    XR_CHECK(objInteraction.State().clicks == 1);

    SendMessageW(objWindow.Handle(), WM_MOUSEMOVE, 0, ClientPoint(fCenterX, fCenterY));
    SendMessageW(objWindow.Handle(), WM_MOUSELEAVE, 0, 0);
    XR_CHECK(!objInteraction.State().hovered);
}

XR_TEST(preview, resize_rebuilds_swap_chain_and_keeps_aspect)
{
    const D3DContext objD3d;
    xr::OverlayInteraction objInteraction;
    PreviewWindow objWindow(objD3d, objInteraction, HiddenOptions());
    SendMessageW(objWindow.Handle(), WM_SIZE, SIZE_RESTORED, MAKELPARAM(400, 600));

    DXGI_SWAP_CHAIN_DESC1 objDesc{};
    XR_CHECK(SUCCEEDED(objWindow.SwapChain()->GetDesc1(&objDesc)));
    XR_CHECK(objDesc.Width == 400 && objDesc.Height == 600);

    const xr::Rect rcRect = objWindow.OverlayRect();
    XR_CHECK_NEAR(rcRect.width, 400.0 * 0.85, 0.5);
    XR_CHECK_NEAR(rcRect.height, rcRect.width / 2.0, 0.5);
    XR_CHECK_NEAR(rcRect.y + rcRect.height * 0.5, 300.0, 0.5);
    objWindow.Draw();
}
