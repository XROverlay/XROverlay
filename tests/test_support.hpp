#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include <d3d11.h>

namespace xrtest {

struct Pixel {
    std::uint8_t m_uB;
    std::uint8_t m_uG;
    std::uint8_t m_uR;
    std::uint8_t m_uA;
};

struct Image {
    std::uint32_t m_uWidth = 0;
    std::uint32_t m_uHeight = 0;
    std::vector<Pixel> m_vecPixels;

    [[nodiscard]] const Pixel& At(std::uint32_t uX, std::uint32_t uY) const { return m_vecPixels[static_cast<std::size_t>(uY) * m_uWidth + uX]; }
};

[[nodiscard]] Image ReadBack(ID3D11Device* pDevice, ID3D11DeviceContext* pContext, ID3D11Texture2D* pTexture);

void WritePng(const std::filesystem::path& objPath, const Image& objPremultiplied);

[[nodiscard]] Image ReadPng(const std::filesystem::path& objPath);

[[nodiscard]] Image Unpremultiply(const Image& objPremultiplied);

}
