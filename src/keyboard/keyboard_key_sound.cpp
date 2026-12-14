#include "keyboard/keyboard_key_sound.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

#include <windows.h>

#include <mmsystem.h>

namespace keyboard {

namespace {

void Put16(std::vector<std::uint8_t>& vecOut, std::uint16_t uV)
{
    vecOut.push_back(static_cast<std::uint8_t>(uV & 0xFF));
    vecOut.push_back(static_cast<std::uint8_t>(uV >> 8));
}

void Put32(std::vector<std::uint8_t>& vecOut, std::uint32_t uV)
{
    for (int iIndex = 0; iIndex < 4; ++iIndex) {
        vecOut.push_back(static_cast<std::uint8_t>((uV >> (8 * iIndex)) & 0xFF));
    }
}

std::uint32_t Get32(const std::vector<std::uint8_t>& vecB, std::size_t nAt)
{
    return static_cast<std::uint32_t>(vecB[nAt]) | (static_cast<std::uint32_t>(vecB[nAt + 1]) << 8) | (static_cast<std::uint32_t>(vecB[nAt + 2]) << 16) |
           (static_cast<std::uint32_t>(vecB[nAt + 3]) << 24);
}

std::uint16_t Get16(const std::vector<std::uint8_t>& vecB, std::size_t nAt)
{
    return static_cast<std::uint16_t>(vecB[nAt] | (vecB[nAt + 1] << 8));
}

}

std::vector<std::uint8_t> SynthesizeClick(std::uint32_t uSampleRate, float fVolume, std::uint32_t uSeed)
{
    const std::uint32_t uCount = uSampleRate * 45 / 1000;
    std::vector<std::uint8_t> vecOut;
    vecOut.reserve(44 + uCount * 2);
    vecOut.insert(vecOut.end(), {'R', 'I', 'F', 'F'});
    Put32(vecOut, 36 + uCount * 2);
    vecOut.insert(vecOut.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    Put32(vecOut, 16);
    Put16(vecOut, 1);
    Put16(vecOut, 1);
    Put32(vecOut, uSampleRate);
    Put32(vecOut, uSampleRate * 2);
    Put16(vecOut, 2);
    Put16(vecOut, 16);
    vecOut.insert(vecOut.end(), {'d', 'a', 't', 'a'});
    Put32(vecOut, uCount * 2);
    std::uint32_t uState = uSeed * 747796405u + 2891336453u;
    float fLow = 0.0f;
    const float fPitch = 1800.0f + static_cast<float>(uSeed % 5) * 90.0f;
    for (std::uint32_t uIndex = 0; uIndex < uCount; ++uIndex) {
        uState = uState * 1664525u + 1013904223u;
        const float fNoise = static_cast<float>(uState >> 8) / static_cast<float>(1u << 24) * 2.0f - 1.0f;
        fLow += 0.35f * (fNoise - fLow);
        const float fT = static_cast<float>(uIndex) / static_cast<float>(uSampleRate);
        const float fBody = std::sin(2.0f * 3.14159265f * fPitch * fT) * std::exp(-fT * 160.0f);
        const float fClick = (fNoise - fLow) * std::exp(-fT * 420.0f);
        const float fS = std::clamp((0.55f * fClick + 0.45f * fBody) * fVolume, -1.0f, 1.0f);
        Put16(vecOut, static_cast<std::uint16_t>(static_cast<std::int16_t>(fS * 32000.0f)));
    }
    return vecOut;
}

std::optional<WavInfo> ParseWav(const std::vector<std::uint8_t>& vecB)
{
    if (vecB.size() < 12 || std::memcmp(vecB.data(), "RIFF", 4) != 0 || std::memcmp(vecB.data() + 8, "WAVE", 4) != 0) {
        return std::nullopt;
    }
    WavInfo objInfo;
    bool bFmt = false;
    std::size_t nAt = 12;
    while (nAt + 8 <= vecB.size()) {
        const std::uint32_t uSize = Get32(vecB, nAt + 4);
        const std::size_t nBody = nAt + 8;
        if (nBody + uSize > vecB.size()) {
            break;
        }
        if (std::memcmp(vecB.data() + nAt, "fmt ", 4) == 0 && uSize >= 16) {
            if (Get16(vecB, nBody) != 1) {
                return std::nullopt;
            }
            objInfo.channels = Get16(vecB, nBody + 2);
            objInfo.sampleRate = Get32(vecB, nBody + 4);
            objInfo.bitsPerSample = Get16(vecB, nBody + 14);
            bFmt = true;
        } else if (std::memcmp(vecB.data() + nAt, "data", 4) == 0) {
            objInfo.dataOffset = nBody;
            objInfo.dataSize = uSize;
            return bFmt ? std::optional<WavInfo>{objInfo} : std::nullopt;
        }
        nAt = nBody + uSize + (uSize & 1u);
    }
    return std::nullopt;
}

bool ScaleVolume(std::vector<std::uint8_t>& vecWav, float fVolume)
{
    const auto optInfo = ParseWav(vecWav);
    if (!optInfo || optInfo->bitsPerSample != 16) {
        return false;
    }
    for (std::size_t nIndex = optInfo->dataOffset; nIndex + 1 < optInfo->dataOffset + optInfo->dataSize; nIndex += 2) {
        const auto iSample = static_cast<std::int16_t>(Get16(vecWav, nIndex));
        const auto iScaled = static_cast<std::int16_t>(std::clamp(static_cast<float>(iSample) * fVolume, -32768.0f, 32767.0f));
        const auto uBits = static_cast<std::uint16_t>(iScaled);
        vecWav[nIndex] = static_cast<std::uint8_t>(uBits & 0xFF);
        vecWav[nIndex + 1] = static_cast<std::uint8_t>(uBits >> 8);
    }
    return true;
}

KeySound::KeySound(const std::filesystem::path& objCustomFile, float fVolume, std::string* pError)
{
    if (!objCustomFile.empty()) {
        std::ifstream objFile(objCustomFile, std::ios::binary);
        std::vector<std::uint8_t> vecBytes{std::istreambuf_iterator<char>(objFile), std::istreambuf_iterator<char>()};
        if (ParseWav(vecBytes)) {
            if (!ScaleVolume(vecBytes, fVolume) && pError) {
                *pError = "volume only applies to 16-bit WAV files; playing '" + objCustomFile.string() + "' at full volume";
            }
            m_vecVariants.push_back(std::move(vecBytes));
            m_bCustom = true;
            return;
        }
        if (pError) {
            *pError = "'" + objCustomFile.string() + "' is missing or not a PCM .wav file; using the built-in click";
        }
    }
    for (std::uint32_t uSeed = 1; uSeed <= 4; ++uSeed) {
        m_vecVariants.push_back(SynthesizeClick(44100, fVolume, uSeed));
    }
}

void KeySound::Play() const
{
    if (m_vecVariants.empty()) {
        return;
    }
    const std::vector<std::uint8_t>& vecWav = m_vecVariants[m_nNext++ % m_vecVariants.size()];
    PlaySoundW(reinterpret_cast<LPCWSTR>(vecWav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

}
