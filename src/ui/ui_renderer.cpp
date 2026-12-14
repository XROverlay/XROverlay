#include "ui/ui_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

#include <dxgi1_2.h>
#include <windows.h>

using Microsoft::WRL::ComPtr;

namespace {

void ThrowIfFailed(HRESULT hrHr, std::string_view svWhat)
{
    if (FAILED(hrHr)) {
        throw std::runtime_error(std::format("{} failed (HRESULT 0x{:08X})", svWhat, static_cast<unsigned long>(hrHr)));
    }
}

std::wstring Widen(std::string_view svText)
{
    if (svText.empty()) {
        return {};
    }
    const int iLength = MultiByteToWideChar(CP_UTF8, 0, svText.data(), static_cast<int>(svText.size()), nullptr, 0);
    std::wstring wstrWide(static_cast<std::size_t>(std::max(iLength, 0)), L'\0');
    if (iLength > 0) {
        MultiByteToWideChar(CP_UTF8, 0, svText.data(), static_cast<int>(svText.size()), wstrWide.data(), iLength);
    }
    return wstrWide;
}

[[nodiscard]] D2D1_COLOR_F ToD2D(const ui::Color& objC) noexcept
{
    return D2D1::ColorF(objC.r, objC.g, objC.b, objC.a);
}

[[nodiscard]] ui::Color Mix(const ui::Color& objA, const ui::Color& objB, float fT) noexcept
{
    return {objA.r + (objB.r - objA.r) * fT, objA.g + (objB.g - objA.g) * fT, objA.b + (objB.b - objA.b) * fT, objA.a};
}

[[nodiscard]] DWRITE_FONT_WEIGHT ToDWrite(ui::FontWeight eWeight) noexcept
{
    switch (eWeight) {
    case ui::FontWeight::Bold:
        return DWRITE_FONT_WEIGHT_BOLD;
    case ui::FontWeight::SemiBold:
        return DWRITE_FONT_WEIGHT_SEMI_BOLD;
    case ui::FontWeight::Normal:
        break;
    }
    return DWRITE_FONT_WEIGHT_NORMAL;
}

[[nodiscard]] DWRITE_TEXT_ALIGNMENT ToTextAlignment(ui::Align eAlign) noexcept
{
    switch (eAlign) {
    case ui::Align::Center:
        return DWRITE_TEXT_ALIGNMENT_CENTER;
    case ui::Align::End:
        return DWRITE_TEXT_ALIGNMENT_TRAILING;
    default:
        return DWRITE_TEXT_ALIGNMENT_LEADING;
    }
}

constexpr ui::Color kObjWhite{1.0f, 1.0f, 1.0f, 1.0f};

[[nodiscard]] ui::Color ContrastOn(const ui::Color& objFill) noexcept
{
    const float fLuminance = 0.2126f * objFill.r + 0.7152f * objFill.g + 0.0722f * objFill.b;
    return fLuminance > 0.6f ? ui::Color{0.06f, 0.06f, 0.08f, 1.0f} : kObjWhite;
}
constexpr ui::Color kObjBlack{0.0f, 0.0f, 0.0f, 1.0f};

}

UiRenderer::UiRenderer(const RenderTarget& objTarget) : m_pD3dContext(objTarget.context)
{
    ThrowIfFailed(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, m_pD2dFactory.GetAddressOf()), "D2D1CreateFactory");

    ComPtr<IDXGIDevice> pDxgiDevice;
    ThrowIfFailed(objTarget.device->QueryInterface(IID_PPV_ARGS(&pDxgiDevice)), "QueryInterface(IDXGIDevice)");
    ThrowIfFailed(m_pD2dFactory->CreateDevice(pDxgiDevice.Get(), &m_pD2dDevice), "ID2D1Factory1::CreateDevice");
    ThrowIfFailed(m_pD2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_pDc), "CreateDeviceContext");

    ComPtr<IDXGISurface> pSurface;
    ThrowIfFailed(objTarget.texture->QueryInterface(IID_PPV_ARGS(&pSurface)), "QueryInterface(IDXGISurface)");
    const D2D1_BITMAP_PROPERTIES1 objProps = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ThrowIfFailed(m_pDc->CreateBitmapFromDxgiSurface(pSurface.Get(), &objProps, &m_pTarget), "CreateBitmapFromDxgiSurface");

    m_pDc->SetDpi(96.0f, 96.0f);
    m_pDc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    m_pDc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    ThrowIfFailed(m_pDc->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &m_pBrush), "CreateSolidColorBrush");

    ThrowIfFailed(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(m_pDwFactory.GetAddressOf())),
                  "DWriteCreateFactory");

    m_fnMeasurer = [this](std::string_view svText, float fFontSize, ui::FontWeight eWeight) { return Measure(svText, fFontSize, eWeight); };
}

IDWriteTextFormat* UiRenderer::Format(float fFontSize, ui::FontWeight eWeight)
{
    const std::pair<int, int> pairKey{static_cast<int>(std::lround(fFontSize * 4.0f)), static_cast<int>(eWeight)};
    auto& objSlot = m_mapFormats[pairKey];
    if (!objSlot) {
        ThrowIfFailed(m_pDwFactory->CreateTextFormat(m_wstrFamily.c_str(), nullptr, ToDWrite(eWeight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                   fFontSize, L"en-us", &objSlot),
                      "CreateTextFormat");
        ThrowIfFailed(objSlot->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER), "SetParagraphAlignment");
        ThrowIfFailed(objSlot->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), "SetWordWrapping");
    }
    return objSlot.Get();
}

void UiRenderer::SetFontFamily(std::string_view svFamily)
{
    if (svFamily == m_strFamilyUtf8) {
        return;
    }
    m_strFamilyUtf8 = std::string{svFamily};
    m_wstrFamily = svFamily.empty() ? std::wstring{L"Segoe UI"} : Widen(svFamily);
    m_mapFormats.clear();
}

ui::TextMetrics UiRenderer::Measure(std::string_view svText, float fFontSize, ui::FontWeight eWeight)
{
    IDWriteTextFormat* pFormat = Format(fFontSize, eWeight);
    const std::wstring wstrWide = Widen(svText);
    ComPtr<IDWriteTextLayout> pLayout;
    ThrowIfFailed(m_pDwFactory->CreateTextLayout(wstrWide.c_str(), static_cast<UINT32>(wstrWide.size()), pFormat, 8192.0f, 8192.0f, &pLayout),
                  "CreateTextLayout");
    DWRITE_TEXT_METRICS objMetrics{};
    ThrowIfFailed(pLayout->GetMetrics(&objMetrics), "IDWriteTextLayout::GetMetrics");
    return {std::ceil(objMetrics.widthIncludingTrailingWhitespace), std::ceil(objMetrics.height)};
}

void UiRenderer::Render(const ui::UiDocument& objDocument)
{
    m_pDc->SetTarget(m_pTarget.Get());
    m_pDc->BeginDraw();
    m_pDc->SetTransform(D2D1::Matrix3x2F::Identity());
    m_pDc->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    if (const ui::Widget* pRoot = objDocument.Root()) {
        DrawWidget(objDocument, *pRoot);
    }
    const HRESULT hrHr = m_pDc->EndDraw();
    m_pDc->SetTarget(nullptr);
    ThrowIfFailed(hrHr, "ID2D1DeviceContext::EndDraw");
    m_pD3dContext->Flush();
    ++m_uRenderCount;
}

void UiRenderer::FillRounded(const D2D1_RECT_F& objRect, float fRadius, const ui::Color& objColor)
{
    m_pBrush->SetColor(ToD2D(objColor));
    const float fR = std::min({fRadius, (objRect.right - objRect.left) * 0.5f, (objRect.bottom - objRect.top) * 0.5f});
    if (fR > 0.0f) {
        m_pDc->FillRoundedRectangle(D2D1::RoundedRect(objRect, fR, fR), m_pBrush.Get());
    } else {
        m_pDc->FillRectangle(objRect, m_pBrush.Get());
    }
}

void UiRenderer::DrawBox(const D2D1_RECT_F& objRect, const ui::Color* pFill, float fRadius, float fBorderWidth, const ui::Color& objBorderColor)
{
    if (pFill && pFill->a > 0.0f) {
        FillRounded(objRect, fRadius, *pFill);
    }
    if (fBorderWidth > 0.0f && objBorderColor.a > 0.0f) {
        const float fInset = fBorderWidth * 0.5f;
        const D2D1_RECT_F objInner{objRect.left + fInset, objRect.top + fInset, objRect.right - fInset, objRect.bottom - fInset};
        const float fR = std::max(0.0f, std::min({fRadius - fInset, (objInner.right - objInner.left) * 0.5f, (objInner.bottom - objInner.top) * 0.5f}));
        m_pBrush->SetColor(ToD2D(objBorderColor));
        m_pDc->DrawRoundedRectangle(D2D1::RoundedRect(objInner, fR, fR), m_pBrush.Get(), fBorderWidth);
    }
}

void UiRenderer::DrawLabel(const std::string& strText, const D2D1_RECT_F& objRect, const ui::Style& objStyle)
{
    if (strText.empty()) {
        return;
    }
    IDWriteTextFormat* pFormat = Format(objStyle.fontSize, objStyle.weight);
    pFormat->SetTextAlignment(ToTextAlignment(objStyle.align));
    const std::wstring wstrWide = Widen(strText);
    m_pBrush->SetColor(ToD2D(objStyle.color));
    const D2D1_RECT_F objInner{objRect.left + objStyle.padding.left, objRect.top + objStyle.padding.top, objRect.right - objStyle.padding.right,
                            objRect.bottom - objStyle.padding.bottom};
    m_pDc->DrawText(wstrWide.c_str(), static_cast<UINT32>(wstrWide.size()), pFormat, objInner, m_pBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void UiRenderer::DrawWidget(const ui::UiDocument& objDoc, const ui::Widget& objW)
{
    const float fOpacity = objDoc.WidgetOpacity(objW);
    if (fOpacity <= 0.0f || objW.rect.width <= 0.0f || objW.rect.height <= 0.0f) {
        return;
    }
    const bool bLayered = fOpacity < 0.999f;
    if (bLayered) {
        m_pDc->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), fOpacity,
                                              nullptr, D2D1_LAYER_OPTIONS1_NONE),
                       nullptr);
    }

    const ui::Style& objS = objW.style;
    const D2D1_RECT_F objRect{objW.rect.x, objW.rect.y, objW.rect.x + objW.rect.width, objW.rect.y + objW.rect.height};
    const ui::Color* pBg = objS.bg ? &*objS.bg : nullptr;

    switch (objW.kind) {
    case ui::WidgetKind::Row:
    case ui::WidgetKind::Column:
    case ui::WidgetKind::Stack:
    case ui::WidgetKind::Panel:
    case ui::WidgetKind::Page:
        DrawBox(objRect, pBg, objS.radius, objS.borderWidth, objS.borderColor);
        for (const ui::Widget& objChild : objW.children) {
            DrawWidget(objDoc, objChild);
        }
        break;
    case ui::WidgetKind::Tabs: {
        const int iSelected = objDoc.SelectedTab(objW);
        const int iHovered = objDoc.HoveredTab(objW);
        ui::Style objLabel = objS;
        objLabel.align = ui::Align::Center;
        objLabel.padding = {};
        for (std::size_t nIndex = 0; nIndex < objW.parts.size() && nIndex < objW.children.size(); ++nIndex) {
            const xr::Rect& rcP = objW.parts[nIndex];
            const D2D1_RECT_F objTab{rcP.x, rcP.y, rcP.x + rcP.width, rcP.y + rcP.height};
            const bool bIsSelected = static_cast<int>(nIndex) == iSelected;
            const float fTabRadius = std::min(objS.radius, rcP.height * 0.5f);
            if (bIsSelected) {
                FillRounded(objTab, fTabRadius, objS.accent);
            } else {
                ui::Color objFill = pBg ? *pBg : ui::Color{1.0f, 1.0f, 1.0f, 0.06f};
                if (static_cast<int>(nIndex) == iHovered) {
                    objFill = Mix(objFill, kObjWhite, 0.12f);
                }
                FillRounded(objTab, fTabRadius, objFill);
            }
            if (objS.borderWidth > 0.0f) {
                m_pBrush->SetColor(ToD2D(objS.borderColor));
                const float fInset = objS.borderWidth * 0.5f;
                m_pDc->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(objTab.left + fInset, objTab.top + fInset, objTab.right - fInset, objTab.bottom - fInset),
                                                            fTabRadius, fTabRadius),
                                          m_pBrush.Get(), objS.borderWidth);
            }
            objLabel.color = bIsSelected ? ContrastOn(objS.accent) : objS.color;
            DrawLabel(objDoc.ResolveText(objW.children[nIndex]), objTab, objLabel);
        }
        if (iSelected >= 0 && static_cast<std::size_t>(iSelected) < objW.children.size()) {
            DrawWidget(objDoc, objW.children[static_cast<std::size_t>(iSelected)]);
        }
        break;
    }
    case ui::WidgetKind::Text:
        DrawBox(objRect, pBg, objS.radius, objS.borderWidth, objS.borderColor);
        DrawLabel(objDoc.ResolveText(objW), objRect, objS);
        break;
    case ui::WidgetKind::Button: {
        ui::Color objFill = pBg ? *pBg : ui::Color{};
        if (objDoc.IsPressed(objW)) {
            objFill = Mix(objFill, kObjBlack, 0.25f);
        } else if (objDoc.IsHovered(objW)) {
            objFill = objS.hoverBg ? *objS.hoverBg : Mix(objFill, kObjWhite, 0.14f);
        }
        DrawBox(objRect, &objFill, objS.radius, objS.borderWidth, objS.borderColor);
        DrawLabel(objDoc.ResolveText(objW), objRect, objS);
        break;
    }
    case ui::WidgetKind::Slider: {
        const ui::SliderGeometry objG = ui::SliderGeometryFor(objW);
        const float fHalf = objG.trackHeight * 0.5f;
        const D2D1_RECT_F objTrack{objG.left, objG.centerY - fHalf, objG.right, objG.centerY + fHalf};
        if (pBg) {
            FillRounded(objTrack, fHalf, *pBg);
        }
        const float fThumbX = objG.left + (objG.right - objG.left) * static_cast<float>(objDoc.WidgetFraction(objW));
        FillRounded({objG.left, objTrack.top, fThumbX, objTrack.bottom}, fHalf, objS.accent);
        const bool bActive = objDoc.IsHovered(objW) || objDoc.IsPressed(objW);
        const float fRadius = objG.thumbRadius + (bActive ? 1.5f : 0.0f);
        m_pBrush->SetColor(ToD2D(objS.color));
        m_pDc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(fThumbX, objG.centerY), fRadius, fRadius), m_pBrush.Get());
        break;
    }
    case ui::WidgetKind::Toggle: {
        const xr::Rect rcT = ui::ToggleRectFor(objW);
        const D2D1_RECT_F objPill{rcT.x, rcT.y, rcT.x + rcT.width, rcT.y + rcT.height};
        const bool bOn = objDoc.WidgetChecked(objW);
        ui::Color objFill = bOn ? objS.accent : (pBg ? *pBg : ui::Color{});
        if (objDoc.IsHovered(objW)) {
            objFill = Mix(objFill, kObjWhite, 0.12f);
        }
        FillRounded(objPill, rcT.height * 0.5f, objFill);
        const float fKnob = rcT.height * 0.5f - 3.0f;
        const float fCx = bOn ? rcT.x + rcT.width - rcT.height * 0.5f : rcT.x + rcT.height * 0.5f;
        m_pBrush->SetColor(ToD2D(objS.color));
        m_pDc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(fCx, rcT.y + rcT.height * 0.5f), fKnob, fKnob), m_pBrush.Get());
        break;
    }
    case ui::WidgetKind::Progress: {
        const float fRadius = objS.radius > 0.0f ? objS.radius : objW.rect.height * 0.5f;
        if (pBg) {
            FillRounded(objRect, fRadius, *pBg);
        }
        const float fFraction = static_cast<float>(objDoc.WidgetFraction(objW));
        if (fFraction > 0.0f) {
            FillRounded({objRect.left, objRect.top, objRect.left + (objRect.right - objRect.left) * fFraction, objRect.bottom}, fRadius, objS.accent);
        }
        break;
    }
    case ui::WidgetKind::Spacer:
        break;
    }

    if (bLayered) {
        m_pDc->PopLayer();
    }
}
