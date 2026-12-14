#pragma once

#include "core/core_d3d_context.hpp"
#include "ui/ui_layout.hpp"
#include "ui/ui_document.hpp"

#include <map>
#include <string>
#include <string_view>
#include <utility>

#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>

class UiRenderer final {
public:
    explicit UiRenderer(const RenderTarget& objTarget);
    explicit UiRenderer(const D3DContext& objD3d) : UiRenderer(objD3d.Target()) {}

    UiRenderer(const UiRenderer&) = delete;
    UiRenderer& operator=(const UiRenderer&) = delete;
    UiRenderer(UiRenderer&&) = delete;
    UiRenderer& operator=(UiRenderer&&) = delete;
    ~UiRenderer() = default;

    [[nodiscard]] const ui::TextMeasurer& Measurer() const noexcept { return m_fnMeasurer; }
    void SetFontFamily(std::string_view svFamily);
    [[nodiscard]] unsigned RenderCount() const noexcept { return m_uRenderCount; }

    void Render(const ui::UiDocument& objDocument);

private:
    [[nodiscard]] IDWriteTextFormat* Format(float fFontSize, ui::FontWeight eWeight);
    [[nodiscard]] ui::TextMetrics Measure(std::string_view svText, float fFontSize, ui::FontWeight eWeight);
    void DrawWidget(const ui::UiDocument& objDocument, const ui::Widget& objWidget);
    void DrawBox(const D2D1_RECT_F& objRect, const ui::Color* pFill, float fRadius, float fBorderWidth, const ui::Color& objBorderColor);
    void DrawLabel(const std::string& strText, const D2D1_RECT_F& objRect, const ui::Style& objStyle);
    void FillRounded(const D2D1_RECT_F& objRect, float fRadius, const ui::Color& objColor);

    ID3D11DeviceContext* m_pD3dContext;
    Microsoft::WRL::ComPtr<ID2D1Factory1> m_pD2dFactory;
    Microsoft::WRL::ComPtr<ID2D1Device> m_pD2dDevice;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> m_pDc;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> m_pTarget;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> m_pBrush;
    Microsoft::WRL::ComPtr<IDWriteFactory> m_pDwFactory;
    std::map<std::pair<int, int>, Microsoft::WRL::ComPtr<IDWriteTextFormat>> m_mapFormats;
    ui::TextMeasurer m_fnMeasurer;
    std::string m_strFamilyUtf8;
    std::wstring m_wstrFamily = L"Segoe UI";
    unsigned m_uRenderCount = 0;
};
