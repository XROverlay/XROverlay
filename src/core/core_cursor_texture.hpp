#pragma once

#include <d3d11.h>
#include <wrl/client.h>

inline constexpr UINT kCursorTextureSize = 64;

[[nodiscard]] Microsoft::WRL::ComPtr<ID3D11Texture2D> CreateCursorTexture(ID3D11Device* pDevice, ID3D11DeviceContext* pContext);
