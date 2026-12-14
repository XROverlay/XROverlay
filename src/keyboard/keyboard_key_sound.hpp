#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace keyboard {

struct WavInfo {
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t bitsPerSample = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;
};

[[nodiscard]] std::vector<std::uint8_t> SynthesizeClick(std::uint32_t uSampleRate = 44100, float fVolume = 1.0f, std::uint32_t uSeed = 1);
[[nodiscard]] std::optional<WavInfo> ParseWav(const std::vector<std::uint8_t>& vecBytes);
[[nodiscard]] bool ScaleVolume(std::vector<std::uint8_t>& vecWav, float fVolume);

class KeySound final {
public:
    KeySound(const std::filesystem::path& objCustomFile, float fVolume, std::string* pError = nullptr);

    void Play() const;
    [[nodiscard]] bool Custom() const noexcept { return m_bCustom; }
    [[nodiscard]] std::size_t VariantCount() const noexcept { return m_vecVariants.size(); }

private:
    std::vector<std::vector<std::uint8_t>> m_vecVariants;
    mutable std::size_t m_nNext = 0;
    bool m_bCustom = false;
};

}
