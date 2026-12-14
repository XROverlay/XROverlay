#include "test_support.hpp"

#include <format>
#include <stdexcept>
#include <string_view>

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace xrtest {

namespace {

void ThrowIfFailed(HRESULT hrHr, std::string_view svWhat)
{
    if (FAILED(hrHr)) {
        throw std::runtime_error(std::format("{} failed (HRESULT 0x{:08X})", svWhat, static_cast<unsigned long>(hrHr)));
    }
}

class ComScope final {
public:
    ComScope() : m_hrHr(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
    ~ComScope()
    {
        if (SUCCEEDED(m_hrHr)) {
            CoUninitialize();
        }
    }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;

private:
    HRESULT m_hrHr;
};

ComPtr<IWICImagingFactory> CreateWicFactory()
{
    ComPtr<IWICImagingFactory> pFactory;
    ThrowIfFailed(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFactory)),
                  "CoCreateInstance(WICImagingFactory)");
    return pFactory;
}

}

Image ReadBack(ID3D11Device* pDevice, ID3D11DeviceContext* pContext, ID3D11Texture2D* pTexture)
{
    D3D11_TEXTURE2D_DESC objDesc{};
    pTexture->GetDesc(&objDesc);
    if (objDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
        throw std::runtime_error("ReadBack expects DXGI_FORMAT_B8G8R8A8_UNORM");
    }
    objDesc.Usage = D3D11_USAGE_STAGING;
    objDesc.BindFlags = 0;
    objDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    objDesc.MiscFlags = 0;

    ComPtr<ID3D11Texture2D> pStaging;
    ThrowIfFailed(pDevice->CreateTexture2D(&objDesc, nullptr, &pStaging), "CreateTexture2D(staging)");
    pContext->CopyResource(pStaging.Get(), pTexture);

    D3D11_MAPPED_SUBRESOURCE objMapped{};
    ThrowIfFailed(pContext->Map(pStaging.Get(), 0, D3D11_MAP_READ, 0, &objMapped), "Map(staging)");

    Image objImage;
    objImage.m_uWidth = objDesc.Width;
    objImage.m_uHeight = objDesc.Height;
    objImage.m_vecPixels.resize(static_cast<std::size_t>(objDesc.Width) * objDesc.Height);
    for (UINT uY = 0; uY < objDesc.Height; ++uY) {
        const auto* pRow = reinterpret_cast<const Pixel*>(static_cast<const std::uint8_t*>(objMapped.pData) + static_cast<std::size_t>(uY) * objMapped.RowPitch);
        for (UINT uX = 0; uX < objDesc.Width; ++uX) {
            objImage.m_vecPixels[static_cast<std::size_t>(uY) * objDesc.Width + uX] = pRow[uX];
        }
    }
    pContext->Unmap(pStaging.Get(), 0);
    return objImage;
}

Image Unpremultiply(const Image& objPremultiplied)
{
    Image objStraight = objPremultiplied;
    for (Pixel& objP : objStraight.m_vecPixels) {
        if (objP.m_uA == 0) {
            objP = {0, 0, 0, 0};
            continue;
        }
        const auto fnRestore = [a = objP.m_uA](std::uint8_t uC) {
            const unsigned uValue = (static_cast<unsigned>(uC) * 255u + a / 2u) / a;
            return static_cast<std::uint8_t>(uValue > 255u ? 255u : uValue);
        };
        objP.m_uB = fnRestore(objP.m_uB);
        objP.m_uG = fnRestore(objP.m_uG);
        objP.m_uR = fnRestore(objP.m_uR);
    }
    return objStraight;
}

void WritePng(const std::filesystem::path& objPath, const Image& objPremultiplied)
{
    const ComScope objCom;
    const Image objStraight = Unpremultiply(objPremultiplied);
    const ComPtr<IWICImagingFactory> pFactory = CreateWicFactory();

    std::filesystem::create_directories(objPath.parent_path());

    ComPtr<IWICStream> pStream;
    ThrowIfFailed(pFactory->CreateStream(&pStream), "CreateStream");
    ThrowIfFailed(pStream->InitializeFromFilename(objPath.c_str(), GENERIC_WRITE), "IWICStream::InitializeFromFilename");

    ComPtr<IWICBitmapEncoder> pEncoder;
    ThrowIfFailed(pFactory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &pEncoder), "CreateEncoder(PNG)");
    ThrowIfFailed(pEncoder->Initialize(pStream.Get(), WICBitmapEncoderNoCache), "IWICBitmapEncoder::Initialize");

    ComPtr<IWICBitmapFrameEncode> pFrame;
    ThrowIfFailed(pEncoder->CreateNewFrame(&pFrame, nullptr), "CreateNewFrame");
    ThrowIfFailed(pFrame->Initialize(nullptr), "IWICBitmapFrameEncode::Initialize");
    ThrowIfFailed(pFrame->SetSize(objStraight.m_uWidth, objStraight.m_uHeight), "SetSize");

    WICPixelFormatGUID objFormat = GUID_WICPixelFormat32bppBGRA;
    ThrowIfFailed(pFrame->SetPixelFormat(&objFormat), "SetPixelFormat");
    if (objFormat != GUID_WICPixelFormat32bppBGRA) {
        throw std::runtime_error("PNG encoder rejected 32bppBGRA");
    }

    const UINT uStride = objStraight.m_uWidth * static_cast<UINT>(sizeof(Pixel));
    const UINT uSize = uStride * objStraight.m_uHeight;
    ThrowIfFailed(pFrame->WritePixels(objStraight.m_uHeight, uStride, uSize,
                                     reinterpret_cast<BYTE*>(const_cast<Pixel*>(objStraight.m_vecPixels.data()))),
                  "WritePixels");
    ThrowIfFailed(pFrame->Commit(), "IWICBitmapFrameEncode::Commit");
    ThrowIfFailed(pEncoder->Commit(), "IWICBitmapEncoder::Commit");
}

Image ReadPng(const std::filesystem::path& objPath)
{
    const ComScope objCom;
    const ComPtr<IWICImagingFactory> pFactory = CreateWicFactory();

    ComPtr<IWICBitmapDecoder> pDecoder;
    ThrowIfFailed(pFactory->CreateDecoderFromFilename(objPath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &pDecoder),
                  "CreateDecoderFromFilename");
    ComPtr<IWICBitmapFrameDecode> pFrame;
    ThrowIfFailed(pDecoder->GetFrame(0, &pFrame), "GetFrame");

    ComPtr<IWICFormatConverter> pConverter;
    ThrowIfFailed(pFactory->CreateFormatConverter(&pConverter), "CreateFormatConverter");
    ThrowIfFailed(pConverter->Initialize(pFrame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                        WICBitmapPaletteTypeCustom),
                  "IWICFormatConverter::Initialize");

    Image objImage;
    ThrowIfFailed(pConverter->GetSize(&objImage.m_uWidth, &objImage.m_uHeight), "GetSize");
    objImage.m_vecPixels.resize(static_cast<std::size_t>(objImage.m_uWidth) * objImage.m_uHeight);
    const UINT uStride = objImage.m_uWidth * static_cast<UINT>(sizeof(Pixel));
    ThrowIfFailed(pConverter->CopyPixels(nullptr, uStride, uStride * objImage.m_uHeight, reinterpret_cast<BYTE*>(objImage.m_vecPixels.data())),
                  "CopyPixels");
    return objImage;
}

}
