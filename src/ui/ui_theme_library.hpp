#pragma once

#include "lang/lang_ast.hpp"
#include "ui/ui_theme_overrides.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ui {

class ThemeLibrary final {
public:
    explicit ThemeLibrary(std::filesystem::path objDirectory, std::shared_ptr<ThemeOverrides> pOverrides = nullptr);

    [[nodiscard]] const lang::Theme* Get(std::string_view svName, std::string& strError);
    [[nodiscard]] const lang::Theme* Base(std::string_view svName, std::string& strError);
    [[nodiscard]] ThemeOverrides* Overrides() const noexcept { return m_pOverrides.get(); }
    [[nodiscard]] std::vector<std::string> Names() const;
    [[nodiscard]] const std::filesystem::path& Directory() const noexcept { return m_objDirectory; }
    void Invalidate() noexcept
    {
        m_mapCache.clear();
        m_mapBase.clear();
    }

private:
    std::filesystem::path m_objDirectory;
    [[nodiscard]] const lang::Theme* Load(std::string_view svName, std::string& strError, bool bWithOverrides);

    std::map<std::string, lang::Theme, std::less<>> m_mapCache;
    std::map<std::string, lang::Theme, std::less<>> m_mapBase;
    std::shared_ptr<ThemeOverrides> m_pOverrides;
    unsigned m_uSeenGeneration = 0;
};

[[nodiscard]] bool IsValidThemeName(std::string_view svName) noexcept;
[[nodiscard]] std::filesystem::path DefaultThemeDirectory(const std::filesystem::path& objLayoutPath);
[[nodiscard]] std::string ThemeFromAction(std::string_view svAction);

}
