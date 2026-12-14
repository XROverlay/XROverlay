#include "core/core_assets.hpp"
#include "ui/ui_theme_library.hpp"

#include "lang/lang_diagnostic.hpp"
#include "lang/lang_parser.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>

namespace ui {

bool IsValidThemeName(std::string_view svName) noexcept
{
    return !svName.empty() && svName.size() <= 64 && std::all_of(svName.begin(), svName.end(), [](char chC) {
        return (chC >= 'a' && chC <= 'z') || (chC >= 'A' && chC <= 'Z') || (chC >= '0' && chC <= '9') || chC == '_' || chC == '-';
    });
}

std::filesystem::path DefaultThemeDirectory(const std::filesystem::path& objLayoutPath)
{
    return objLayoutPath.parent_path().parent_path() / "themes";
}

std::string ThemeFromAction(std::string_view svAction)
{
    constexpr std::string_view svPrefix = "set_theme(";
    if (!svAction.starts_with(svPrefix) || !svAction.ends_with(')')) {
        return {};
    }
    std::string_view svInner = svAction.substr(svPrefix.size(), svAction.size() - svPrefix.size() - 1);
    if (svInner.size() >= 2 && svInner.front() == '"' && svInner.back() == '"') {
        svInner = svInner.substr(1, svInner.size() - 2);
    }
    return IsValidThemeName(svInner) ? std::string{svInner} : std::string{};
}

ThemeLibrary::ThemeLibrary(std::filesystem::path objDirectory, std::shared_ptr<ThemeOverrides> pOverrides)
    : m_objDirectory(std::move(objDirectory)), m_pOverrides(std::move(pOverrides))
{
}

const lang::Theme* ThemeLibrary::Get(std::string_view svName, std::string& strError)
{
    if (m_pOverrides && m_pOverrides->Generation() != m_uSeenGeneration) {
        m_uSeenGeneration = m_pOverrides->Generation();
        m_mapCache.clear();
    }
    return Load(svName, strError, true);
}

const lang::Theme* ThemeLibrary::Base(std::string_view svName, std::string& strError)
{
    return Load(svName, strError, false);
}

const lang::Theme* ThemeLibrary::Load(std::string_view svName, std::string& strError, bool bWithOverrides)
{
    auto& mapCache = bWithOverrides ? m_mapCache : m_mapBase;
    if (const auto itIt = mapCache.find(svName); itIt != mapCache.end()) {
        return &itIt->second;
    }
    if (!IsValidThemeName(svName)) {
        strError = "theme names may only use letters, digits, '_' and '-'";
        return nullptr;
    }
    const std::filesystem::path objPath = m_objDirectory / (std::string{svName} + ".xrtheme");
    const std::optional<std::string> optSource = assets::Read(objPath);
    if (!optSource) {
        strError = "unknown theme '" + std::string{svName} + "' (no " + objPath.string() + ")";
        return nullptr;
    }
    const std::string& strSource = *optSource;
    const lang::TokenMap* pOverrides = bWithOverrides && m_pOverrides ? m_pOverrides->For(svName) : nullptr;
    lang::ThemeParseResult objParsed = lang::ParseTheme(strSource, pOverrides);
    if (objParsed.error) {
        strError = "in theme " + lang::FormatDiagnostic(objPath.string(), *objParsed.error);
        return nullptr;
    }
    if (objParsed.theme->name.empty()) {
        objParsed.theme->name = std::string{svName};
    }
    return &mapCache.emplace(std::string{svName}, std::move(*objParsed.theme)).first->second;
}

std::vector<std::string> ThemeLibrary::Names() const
{
    std::vector<std::string> vecNames;
    std::error_code objEc;
    for (const auto& objEntry : std::filesystem::directory_iterator(m_objDirectory, objEc)) {
        if (objEntry.path().extension() == ".xrtheme") {
            vecNames.push_back(objEntry.path().stem().string());
        }
    }
    if (vecNames.empty()) {
        const std::string strPrefix = assets::KeyFor(m_objDirectory) + "/";
        for (const std::string& strKey : assets::EmbeddedKeys()) {
            if (strPrefix.size() > 1 && strKey.starts_with(strPrefix) && strKey.ends_with(".xrtheme") && strKey.find('/', strPrefix.size()) == std::string::npos) {
                vecNames.push_back(std::filesystem::path{strKey}.stem().string());
            }
        }
    }
    std::sort(vecNames.begin(), vecNames.end());
    return vecNames;
}

}
