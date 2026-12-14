#include "core/core_cursor_texture.hpp"

#include <format>
#include <stdexcept>
#include <string_view>

#include <d2d1_1.h>
#include <dxgi1_2.h>

using Microsoft::WRL::ComPtr;

namespace {

void ThrowIfFailed(HRESULT hrHr, std::string_view svWhat)
{
    if (FAILED(hrHr)) {
        throw std::runtime_error(std::format("{} failed (HRESULT 0x{:08X})", svWhat, static_cast<unsigned long>(hrHr)));
    }
}

}

ComPtr<ID3D11Texture2D> CreateCursorTexture(ID3D11Device* pDevice, ID3D11DeviceContext* pContext)
{
    D3D11_TEXTURE2D_DESC objDesc{};
    objDesc.Width = kCursorTextureSize;
    objDesc.Height = kCursorTextureSize;
    objDesc.MipLevels = 1;
    objDesc.ArraySize = 1;
    objDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    objDesc.SampleDesc.Count = 1;
    objDesc.Usage = D3D11_USAGE_DEFAULT;
    objDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    ComPtr<ID3D11Texture2D> pTexture;
    ThrowIfFailed(pDevice->CreateTexture2D(&objDesc, nullptr, &pTexture), "CreateTexture2D(cursor)");

    ComPtr<ID2D1Factory1> pFactory;
    ThrowIfFailed(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, pFactory.GetAddressOf()), "D2D1CreateFactory");
    ComPtr<IDXGIDevice> pDxgiDevice;
    ThrowIfFailed(pDevice->QueryInterface(IID_PPV_ARGS(&pDxgiDevice)), "QueryInterface(IDXGIDevice)");
    ComPtr<ID2D1Device> pD2dDevice;
    ThrowIfFailed(pFactory->CreateDevice(pDxgiDevice.Get(), &pD2dDevice), "ID2D1Factory1::CreateDevice");
    ComPtr<ID2D1DeviceContext> pDc;
    ThrowIfFailed(pD2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &pDc), "CreateDeviceContext");

    ComPtr<IDXGISurface> pSurface;
    ThrowIfFailed(pTexture.As(&pSurface), "QueryInterface(IDXGISurface)");
    const D2D1_BITMAP_PROPERTIES1 objProps = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> pTarget;
    ThrowIfFailed(pDc->CreateBitmapFromDxgiSurface(pSurface.Get(), &objProps, &pTarget), "CreateBitmapFromDxgiSurface");

    ComPtr<ID2D1SolidColorBrush> pRing;
    ComPtr<ID2D1SolidColorBrush> pDot;
    ThrowIfFailed(pDc->CreateSolidColorBrush(D2D1::ColorF(0.05f, 0.07f, 0.10f, 0.85f), &pRing), "CreateSolidColorBrush");
    ThrowIfFailed(pDc->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.95f), &pDot), "CreateSolidColorBrush");

    constexpr float fCenter = static_cast<float>(kCursorTextureSize) * 0.5f;
    pDc->SetTarget(pTarget.Get());
    pDc->SetDpi(96.0f, 96.0f);
    pDc->BeginDraw();
    pDc->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    pDc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(fCenter, fCenter), 26.0f, 26.0f), pRing.Get());
    pDc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(fCenter, fCenter), 19.0f, 19.0f), pDot.Get());
    const HRESULT hrHr = pDc->EndDraw();
    pDc->SetTarget(nullptr);
    ThrowIfFailed(hrHr, "ID2D1DeviceContext::EndDraw");
    pContext->Flush();
    return pTexture;
}
