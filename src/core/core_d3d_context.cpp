#include "core/core_d3d_context.hpp"

#include <array>
#include <format>
#include <stdexcept>
#include <string_view>

#include <d2d1_1.h>
#include <dwrite.h>
#include <dxgi1_2.h>

using Microsoft::WRL::ComPtr;

namespace {

void ThrowIfFailed(HRESULT hrHr, std::string_view svWhat)
{
    if (FAILED(hrHr)) {
        throw std::runtime_error(std::format("{} failed (HRESULT 0x{:08X})", svWhat, static_cast<unsigned long>(hrHr)));
    }
}

constexpr std::wstring_view kWsvText = L"XROverlay - Hello World";

}

D3DContext::D3DContext(std::int32_t iAdapterIndex)
{
    CreateDevice(iAdapterIndex);
    CreateTexture();
    RenderHelloWorld();
}

void D3DContext::CreateDevice(std::int32_t iAdapterIndex)
{
    ComPtr<IDXGIAdapter1> pAdapter;
    if (iAdapterIndex >= 0) {
        ComPtr<IDXGIFactory1> pFactory;
        ThrowIfFailed(CreateDXGIFactory1(IID_PPV_ARGS(&pFactory)), "CreateDXGIFactory1");
        if (FAILED(pFactory->EnumAdapters1(static_cast<UINT>(iAdapterIndex), &pAdapter))) {
            pAdapter.Reset();
        }
    }

    constexpr std::array rgLevels{
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };

    ThrowIfFailed(
        D3D11CreateDevice(
            pAdapter.Get(),
            pAdapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            rgLevels.data(),
            static_cast<UINT>(rgLevels.size()),
            D3D11_SDK_VERSION,
            &m_pDevice,
            nullptr,
            &m_pContext),
        "D3D11CreateDevice");
}

void D3DContext::CreateTexture()
{
    D3D11_TEXTURE2D_DESC objDesc{};
    objDesc.Width = Width;
    objDesc.Height = Height;
    objDesc.MipLevels = 1;
    objDesc.ArraySize = 1;
    objDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    objDesc.SampleDesc.Count = 1;
    objDesc.Usage = D3D11_USAGE_DEFAULT;
    objDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    ThrowIfFailed(m_pDevice->CreateTexture2D(&objDesc, nullptr, &m_pTexture), "CreateTexture2D");
}

void D3DContext::RenderHelloWorld()
{
    ComPtr<ID2D1Factory1> pD2dFactory;
    ThrowIfFailed(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, pD2dFactory.GetAddressOf()), "D2D1CreateFactory");

    ComPtr<IDXGIDevice> pDxgiDevice;
    ThrowIfFailed(m_pDevice.As(&pDxgiDevice), "QueryInterface(IDXGIDevice)");

    ComPtr<ID2D1Device> pD2dDevice;
    ThrowIfFailed(pD2dFactory->CreateDevice(pDxgiDevice.Get(), &pD2dDevice), "ID2D1Factory1::CreateDevice");

    ComPtr<ID2D1DeviceContext> pDc;
    ThrowIfFailed(pD2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &pDc), "CreateDeviceContext");

    ComPtr<IDXGISurface> pSurface;
    ThrowIfFailed(m_pTexture.As(&pSurface), "QueryInterface(IDXGISurface)");

    const D2D1_BITMAP_PROPERTIES1 objBitmapProps = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));

    ComPtr<ID2D1Bitmap1> pTarget;
    ThrowIfFailed(pDc->CreateBitmapFromDxgiSurface(pSurface.Get(), &objBitmapProps, &pTarget), "CreateBitmapFromDxgiSurface");

    ComPtr<IDWriteFactory> pDwFactory;
    ThrowIfFailed(
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(pDwFactory.GetAddressOf())),
        "DWriteCreateFactory");

    ComPtr<IDWriteTextFormat> pTextFormat;
    ThrowIfFailed(
        pDwFactory->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            34.0f,
            L"en-us",
            &pTextFormat),
        "CreateTextFormat");
    ThrowIfFailed(pTextFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER), "SetTextAlignment");
    ThrowIfFailed(pTextFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER), "SetParagraphAlignment");
    ThrowIfFailed(pTextFormat->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), "SetWordWrapping");

    ComPtr<ID2D1SolidColorBrush> pCardBrush;
    ComPtr<ID2D1SolidColorBrush> pBorderBrush;
    ComPtr<ID2D1SolidColorBrush> pTextBrush;
    ThrowIfFailed(pDc->CreateSolidColorBrush(D2D1::ColorF(0.07f, 0.08f, 0.10f, 0.94f), &pCardBrush), "CreateSolidColorBrush");
    ThrowIfFailed(pDc->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f), &pBorderBrush), "CreateSolidColorBrush");
    ThrowIfFailed(pDc->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &pTextBrush), "CreateSolidColorBrush");

    constexpr float fW = static_cast<float>(Width);
    constexpr float fH = static_cast<float>(Height);
    const D2D1_ROUNDED_RECT objCard = D2D1::RoundedRect(D2D1::RectF(xr::card::kInset, xr::card::kInset, fW - xr::card::kInset, fH - xr::card::kInset), xr::card::kRadius, xr::card::kRadius);

    pDc->SetTarget(pTarget.Get());
    pDc->SetDpi(96.0f, 96.0f);
    pDc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    pDc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    pDc->BeginDraw();
    pDc->SetTransform(D2D1::Matrix3x2F::Identity());
    pDc->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    pDc->FillRoundedRectangle(objCard, pCardBrush.Get());
    pDc->DrawRoundedRectangle(objCard, pBorderBrush.Get(), 2.0f);
    pDc->DrawText(
        kWsvText.data(),
        static_cast<UINT32>(kWsvText.size()),
        pTextFormat.Get(),
        D2D1::RectF(0.0f, 0.0f, fW, fH),
        pTextBrush.Get(),
        D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    ThrowIfFailed(pDc->EndDraw(), "ID2D1DeviceContext::EndDraw");

    pDc->SetTarget(nullptr);
    m_pContext->Flush();
}
