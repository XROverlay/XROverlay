#include "core/core_assets.hpp"

#include <charconv>
#include <fstream>
#include <iterator>
#include <map>

#include <windows.h>

namespace assets {

namespace {

std::string_view Resource(int iId)
{
    const HMODULE hModule = GetModuleHandleW(nullptr);
    const HRSRC hInfo = FindResourceW(hModule, MAKEINTRESOURCEW(iId), MAKEINTRESOURCEW(10));
    const HGLOBAL hData = hInfo ? LoadResource(hModule, hInfo) : nullptr;
    const void* pData = hData ? LockResource(hData) : nullptr;
    return pData ? std::string_view{static_cast<const char*>(pData), SizeofResource(hModule, hInfo)} : std::string_view{};
}

const std::map<std::string, int, std::less<>>& Index()
{
    static const std::map<std::string, int, std::less<>> s_mapIndex = [] {
        std::map<std::string, int, std::less<>> mapIndex;
        const std::string_view svIndex = Resource(kIndexResourceId);
        std::size_t uPos = 0;
        while (uPos < svIndex.size()) {
            std::size_t uEnd = svIndex.find('\n', uPos);
            if (uEnd == std::string_view::npos) {
                uEnd = svIndex.size();
            }
            std::string_view svLine = svIndex.substr(uPos, uEnd - uPos);
            uPos = uEnd + 1;
            if (!svLine.empty() && svLine.back() == '\r') {
                svLine.remove_suffix(1);
            }
            const std::size_t uBar = svLine.find('|');
            int iId = 0;
            if (uBar != std::string_view::npos && std::from_chars(svLine.data(), svLine.data() + uBar, iId).ec == std::errc{}) {
                mapIndex.emplace(std::string{svLine.substr(uBar + 1)}, iId);
            }
        }
        return mapIndex;
    }();
    return s_mapIndex;
}

}

std::string KeyFor(const std::filesystem::path& objPath)
{
    std::vector<std::string> vecParts;
    for (const std::filesystem::path& objPart : objPath.lexically_normal()) {
        vecParts.push_back(objPart.generic_string());
    }
    for (std::size_t i = vecParts.size(); i-- > 0;) {
        if (vecParts[i] == "assets") {
            std::string strKey = "assets";
            for (std::size_t j = i + 1; j < vecParts.size(); ++j) {
                strKey += "/" + vecParts[j];
            }
            return strKey;
        }
    }
    return {};
}

std::optional<std::string> Embedded(std::string_view svKey)
{
    const auto& mapIndex = Index();
    const auto it = mapIndex.find(svKey);
    if (it == mapIndex.end()) {
        return std::nullopt;
    }
    return std::string{Resource(it->second)};
}

std::vector<std::string> EmbeddedKeys()
{
    std::vector<std::string> vecKeys;
    for (const auto& [strKey, iId] : Index()) {
        vecKeys.push_back(strKey);
    }
    return vecKeys;
}

std::optional<std::string> Read(const std::filesystem::path& objPath)
{
    if (std::ifstream objFile{objPath, std::ios::binary}) {
        return std::string{std::istreambuf_iterator<char>(objFile), std::istreambuf_iterator<char>()};
    }
    const std::string strKey = KeyFor(objPath);
    return strKey.empty() ? std::nullopt : Embedded(strKey);
}

}
