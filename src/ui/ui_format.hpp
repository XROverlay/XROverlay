#pragma once

#include "ui/ui_widget.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ui {

using VariableLookup = std::function<const VarValue*(std::string_view)>;

[[nodiscard]] std::pair<std::string_view, std::string_view> SplitBinding(std::string_view svBinding) noexcept;

[[nodiscard]] std::string FormatValue(const VarValue& objValue, std::string_view svFormat);

[[nodiscard]] std::string Interpolate(std::string_view svText, const VariableLookup& fnLookup);

void CollectBindings(std::string_view svText, std::vector<std::string>& vecNames);

}
