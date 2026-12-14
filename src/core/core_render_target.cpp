#include "core/core_render_target.hpp"

#include <format>
#include <stdexcept>

OffscreenTarget::OffscreenTarget(ID3D11Device* pDevice, ID3D11DeviceContext* pContext, UINT uWidth, UINT uHeight)
    : m_pDevice(pDevice), m_pContext(pContext), m_uWidth(uWidth), m_uHeight(uHeight)
{
    D3D11_TEXTURE2D_DESC objDesc{};
    objDesc.Width = uWidth;
    objDesc.Height = uHeight;
    objDesc.MipLevels = 1;
    objDesc.ArraySize = 1;
    objDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    objDesc.SampleDesc.Count = 1;
    objDesc.Usage = D3D11_USAGE_DEFAULT;
    objDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    const HRESULT hrHr = pDevice->CreateTexture2D(&objDesc, nullptr, &m_pTexture);
    if (FAILED(hrHr)) {
        throw std::runtime_error(std::format("CreateTexture2D({}x{}) failed (HRESULT 0x{:08X})", uWidth, uHeight, static_cast<unsigned long>(hrHr)));
    }
}
