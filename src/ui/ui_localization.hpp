#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ui {

using TranslationTable = std::map<std::string, std::string, std::less<>>;

[[nodiscard]] std::vector<std::string> LocaleCandidates(std::string_view svLocale);
[[nodiscard]] std::string SystemLocale();
[[nodiscard]] TranslationTable ParseTranslations(std::string_view svJson, std::string* pError = nullptr);
[[nodiscard]] TranslationTable LoadTranslations(const std::filesystem::path& objDirectory, std::string_view svLocale, std::vector<std::string>* vecLoaded = nullptr);

}
