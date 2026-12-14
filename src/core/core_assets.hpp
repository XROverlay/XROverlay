#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace assets {

inline constexpr int kIndexResourceId = 100;

[[nodiscard]] std::optional<std::string> Read(const std::filesystem::path& objPath);
[[nodiscard]] std::optional<std::string> Embedded(std::string_view svKey);
[[nodiscard]] std::vector<std::string> EmbeddedKeys();
[[nodiscard]] std::string KeyFor(const std::filesystem::path& objPath);

}
