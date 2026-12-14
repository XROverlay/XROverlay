#pragma once

#include <d3d11.h>
#include <wrl/client.h>

struct RenderTarget {
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    ID3D11Texture2D* texture = nullptr;
    UINT width = 0;
    UINT height = 0;
};

class OffscreenTarget final {
public:
    OffscreenTarget(ID3D11Device* pDevice, ID3D11DeviceContext* pContext, UINT uWidth, UINT uHeight);

    [[nodiscard]] RenderTarget Target() const noexcept { return {m_pDevice, m_pContext, m_pTexture.Get(), m_uWidth, m_uHeight}; }
    [[nodiscard]] ID3D11Texture2D* Texture() const noexcept { return m_pTexture.Get(); }

private:
    ID3D11Device* m_pDevice;
    ID3D11DeviceContext* m_pContext;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pTexture;
    UINT m_uWidth;
    UINT m_uHeight;
};
