#include "test_framework.hpp"
#include "test_support.hpp"

#include "core/core_d3d_context.hpp"

#include <filesystem>
#include <utility>

#ifndef XROVERLAY_PREVIEW_PNG
#error "XROVERLAY_PREVIEW_PNG must point at build/test_preview.png"
#endif

namespace {

const D3DContext& SharedContext()
{
    static const D3DContext objContext;
    return objContext;
}

const xrtest::Image& Snapshot()
{
    static const xrtest::Image objImage = [] {
        const auto& objCtx = SharedContext();
        return xrtest::ReadBack(objCtx.Device(), objCtx.Context(), objCtx.Texture());
    }();
    return objImage;
}

}

XR_TEST(render, device_is_headless_bgra_hardware_device)
{
    const auto& objCtx = SharedContext();
    XR_CHECK(objCtx.Device() != nullptr);
    XR_CHECK(objCtx.Context() != nullptr);
    XR_CHECK((objCtx.Device()->GetCreationFlags() & D3D11_CREATE_DEVICE_BGRA_SUPPORT) != 0);
    XR_CHECK(objCtx.Device()->GetFeatureLevel() >= D3D_FEATURE_LEVEL_10_0);
}

XR_TEST(render, texture_is_gpu_only_bgra_render_target)
{
    D3D11_TEXTURE2D_DESC objDesc{};
    SharedContext().Texture()->GetDesc(&objDesc);
    XR_CHECK(objDesc.Width == 512);
    XR_CHECK(objDesc.Height == 256);
    XR_CHECK(objDesc.MipLevels == 1);
    XR_CHECK(objDesc.ArraySize == 1);
    XR_CHECK(objDesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM);
    XR_CHECK(objDesc.SampleDesc.Count == 1);
    XR_CHECK(objDesc.Usage == D3D11_USAGE_DEFAULT);
    XR_CHECK(objDesc.CPUAccessFlags == 0);
    XR_CHECK((objDesc.BindFlags & D3D11_BIND_RENDER_TARGET) != 0);
    XR_CHECK((objDesc.BindFlags & D3D11_BIND_SHADER_RESOURCE) != 0);
}

XR_TEST(render, staging_readback_matches_texture_size)
{
    const auto& objImage = Snapshot();
    XR_CHECK(objImage.m_uWidth == D3DContext::Width);
    XR_CHECK(objImage.m_uHeight == D3DContext::Height);
    XR_CHECK(objImage.m_vecPixels.size() == static_cast<std::size_t>(D3DContext::Width) * D3DContext::Height);
}

XR_TEST(render, corners_outside_card_are_transparent)
{
    const auto& objImage = Snapshot();
    const std::uint32_t uR = objImage.m_uWidth - 1;
    const std::uint32_t uB = objImage.m_uHeight - 1;
    for (const auto [uX, uY] : {std::pair{0u, 0u}, std::pair{uR, 0u}, std::pair{0u, uB}, std::pair{uR, uB}, std::pair{6u, 6u}, std::pair{uR - 6u, uB - 6u}}) {
        XR_CHECK(objImage.At(uX, uY).m_uA == 0);
    }
}

XR_TEST(render, card_region_is_opaque_and_dark)
{
    const auto& objImage = Snapshot();
    int iOpaque = 0;
    for (std::uint32_t uY = 40; uY < 216; ++uY) {
        for (std::uint32_t uX = 40; uX < 472; ++uX) {
            iOpaque += objImage.At(uX, uY).m_uA >= 230 ? 1 : 0;
        }
    }
    XR_CHECK(iOpaque == (216 - 40) * (472 - 40));
    for (const auto [uX, uY] : {std::pair{24u, 40u}, std::pair{24u, 216u}, std::pair{488u, 40u}, std::pair{256u, 30u}}) {
        const auto& objP = objImage.At(uX, uY);
        XR_CHECK(objP.m_uA >= 230);
        XR_CHECK(objP.m_uR < 48 && objP.m_uG < 48 && objP.m_uB < 48);
    }
}

XR_TEST(render, text_is_drawn_in_white_near_center)
{
    const auto& objImage = Snapshot();
    int iWhitePixels = 0;
    std::uint32_t uMinX = objImage.m_uWidth;
    std::uint32_t uMaxX = 0;
    for (std::uint32_t uY = 0; uY < objImage.m_uHeight; ++uY) {
        for (std::uint32_t uX = 0; uX < objImage.m_uWidth; ++uX) {
            const auto& objP = objImage.At(uX, uY);
            if (objP.m_uR > 220 && objP.m_uG > 220 && objP.m_uB > 220 && objP.m_uA > 220) {
                ++iWhitePixels;
                uMinX = uX < uMinX ? uX : uMinX;
                uMaxX = uX > uMaxX ? uX : uMaxX;
                XR_CHECK(uY > 64 && uY < 192);
            }
        }
    }
    XR_CHECK(iWhitePixels > 300);
    XR_CHECK(uMinX > 16 && uMaxX < objImage.m_uWidth - 16);
    const std::uint32_t uCenter = (uMinX + uMaxX) / 2;
    XR_CHECK(uCenter > 236 && uCenter < 276);
}

XR_TEST(render, output_is_valid_premultiplied_alpha)
{
    for (const auto& objP : Snapshot().m_vecPixels) {
        XR_CHECK(objP.m_uR <= objP.m_uA && objP.m_uG <= objP.m_uA && objP.m_uB <= objP.m_uA);
    }
}

XR_TEST(render, antialiased_edges_have_partial_alpha)
{
    int iPartial = 0;
    for (const auto& objP : Snapshot().m_vecPixels) {
        iPartial += (objP.m_uA > 0 && objP.m_uA < 230) ? 1 : 0;
    }
    XR_CHECK(iPartial > 50);
}

XR_TEST(render, snapshot_png_is_written_and_round_trips)
{
    const std::filesystem::path objPath{XROVERLAY_PREVIEW_PNG};
    std::filesystem::remove(objPath);
    const auto& objImage = Snapshot();
    xrtest::WritePng(objPath, objImage);
    XR_CHECK(std::filesystem::exists(objPath));
    XR_CHECK(std::filesystem::file_size(objPath) > 1000);

    const xrtest::Image objDecoded = xrtest::ReadPng(objPath);
    const xrtest::Image objExpected = xrtest::Unpremultiply(objImage);
    XR_CHECK(objDecoded.m_uWidth == objImage.m_uWidth);
    XR_CHECK(objDecoded.m_uHeight == objImage.m_uHeight);
    for (std::size_t nIndex = 0; nIndex < objDecoded.m_vecPixels.size(); ++nIndex) {
        const auto& objA = objDecoded.m_vecPixels[nIndex];
        const auto& objB = objExpected.m_vecPixels[nIndex];
        XR_CHECK(objA.m_uA == objB.m_uA);
        if (objA.m_uA != 0) {
            XR_CHECK(objA.m_uR == objB.m_uR && objA.m_uG == objB.m_uG && objA.m_uB == objB.m_uB);
        }
    }
}

XR_TEST(render, invalid_adapter_index_falls_back_to_default_adapter)
{
    const D3DContext objCtx(9999);
    XR_CHECK(objCtx.Device() != nullptr);
    XR_CHECK(objCtx.Texture() != nullptr);
}
