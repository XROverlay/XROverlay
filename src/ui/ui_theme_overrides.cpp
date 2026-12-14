#include "ui/ui_theme_overrides.hpp"

#include "ui/ui_theme_library.hpp"

#include <format>
#include <fstream>
#include <iterator>
#include <system_error>

namespace ui {

lang::Value NumberToken(double dNumber)
{
    lang::Value objV;
    objV.kind = lang::ValueKind::Number;
    objV.number = dNumber;
    objV.text = std::format("{}", dNumber);
    return objV;
}

lang::Value ColorToken(std::uint32_t uRgba)
{
    lang::Value objV;
    objV.kind = lang::ValueKind::Color;
    objV.color = uRgba;
    objV.text = std::format("#{:08X}", uRgba);
    return objV;
}

std::string SerializeToken(const lang::Value& objValue)
{
    switch (objValue.kind) {
    case lang::ValueKind::Color:
        return std::format("#{:08X}", objValue.color);
    case lang::ValueKind::Number:
        return std::format("{}", objValue.number);
    case lang::ValueKind::String:
        return "\"" + objValue.text + "\"";
    default:
        return objValue.text;
    }
}

ThemeOverrides::ThemeOverrides(std::filesystem::path objDirectory) : m_objDirectory(std::move(objDirectory)) {}

lang::TokenMap& ThemeOverrides::Load(std::string_view svTheme)
{
    if (const auto itIt = m_mapThemes.find(svTheme); itIt != m_mapThemes.end()) {
        return itIt->second;
    }
    lang::TokenMap objTokens;
    if (!m_objDirectory.empty() && IsValidThemeName(svTheme)) {
        std::ifstream objFile(m_objDirectory / (std::string{svTheme} + ".xrtheme"), std::ios::binary);
        if (objFile) {
            const std::string strSource{std::istreambuf_iterator<char>(objFile), std::istreambuf_iterator<char>()};
            if (const lang::ThemeParseResult objParsed = lang::ParseTheme(strSource); objParsed.theme) {
                objTokens = objParsed.theme->tokens;
            }
        }
    }
    return m_mapThemes.emplace(std::string{svTheme}, std::move(objTokens)).first->second;
}

const lang::TokenMap* ThemeOverrides::For(std::string_view svTheme)
{
    const lang::TokenMap& objTokens = Load(svTheme);
    return objTokens.empty() ? nullptr : &objTokens;
}

void ThemeOverrides::Save(std::string_view svTheme)
{
    if (m_objDirectory.empty() || !IsValidThemeName(svTheme)) {
        return;
    }
    std::error_code objEc;
    std::filesystem::create_directories(m_objDirectory, objEc);
    const std::filesystem::path objPath = m_objDirectory / (std::string{svTheme} + ".xrtheme");
    const lang::TokenMap& objTokens = Load(svTheme);
    if (objTokens.empty()) {
        std::filesystem::remove(objPath, objEc);
        return;
    }
    std::ofstream objFile(objPath, std::ios::binary | std::ios::trunc);
    for (const auto& [objKey, objValue] : objTokens) {
        objFile << objKey << ": " << SerializeToken(objValue) << "\n";
    }
}

void ThemeOverrides::Set(std::string_view svTheme, std::string_view svToken, lang::Value objValue)
{
    Load(svTheme)[std::string{svToken}] = std::move(objValue);
    Save(svTheme);
    ++m_uGeneration;
}

void ThemeOverrides::Clear(std::string_view svTheme, std::string_view svToken)
{
    lang::TokenMap& objTokens = Load(svTheme);
    if (const auto itIt = objTokens.find(svToken); itIt != objTokens.end()) {
        objTokens.erase(itIt);
        Save(svTheme);
        ++m_uGeneration;
    }
}

void ThemeOverrides::Reset(std::string_view svTheme)
{
    Load(svTheme).clear();
    Save(svTheme);
    ++m_uGeneration;
}

}
