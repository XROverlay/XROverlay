#pragma once

#include "core/core_card_layout.hpp"
#include "core/core_render_target.hpp"

#include <cstdint>

#include <d3d11.h>
#include <wrl/client.h>

class D3DContext final {
public:
    static constexpr UINT Width = xr::card::kWidth;
    static constexpr UINT Height = xr::card::kHeight;

    explicit D3DContext(std::int32_t iAdapterIndex = -1);

    D3DContext(const D3DContext&) = delete;
    D3DContext& operator=(const D3DContext&) = delete;
    D3DContext(D3DContext&&) noexcept = default;
    D3DContext& operator=(D3DContext&&) noexcept = default;
    ~D3DContext() = default;

    [[nodiscard]] ID3D11Device* Device() const noexcept { return m_pDevice.Get(); }
    [[nodiscard]] ID3D11DeviceContext* Context() const noexcept { return m_pContext.Get(); }
    [[nodiscard]] ID3D11Texture2D* Texture() const noexcept { return m_pTexture.Get(); }
    [[nodiscard]] RenderTarget Target() const noexcept { return {m_pDevice.Get(), m_pContext.Get(), m_pTexture.Get(), Width, Height}; }

private:
    void CreateDevice(std::int32_t iAdapterIndex);
    void CreateTexture();
    void RenderHelloWorld();

    Microsoft::WRL::ComPtr<ID3D11Device> m_pDevice;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_pContext;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pTexture;
};
