#pragma once

#include "lang/lang_parser.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace ui {

class ThemeOverrides final {
public:
    explicit ThemeOverrides(std::filesystem::path objDirectory);

    [[nodiscard]] const lang::TokenMap* For(std::string_view svTheme);
    void Set(std::string_view svTheme, std::string_view svToken, lang::Value objValue);
    void Clear(std::string_view svTheme, std::string_view svToken);
    void Reset(std::string_view svTheme);
    [[nodiscard]] unsigned Generation() const noexcept { return m_uGeneration; }
    [[nodiscard]] const std::filesystem::path& Directory() const noexcept { return m_objDirectory; }

private:
    lang::TokenMap& Load(std::string_view svTheme);
    void Save(std::string_view svTheme);

    std::filesystem::path m_objDirectory;
    std::map<std::string, lang::TokenMap, std::less<>> m_mapThemes;
    unsigned m_uGeneration = 0;
};

[[nodiscard]] lang::Value NumberToken(double dNumber);
[[nodiscard]] lang::Value ColorToken(std::uint32_t uRgba);
[[nodiscard]] std::string SerializeToken(const lang::Value& objValue);

}
