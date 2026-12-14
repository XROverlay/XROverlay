#pragma once

#include "lang/lang_ast.hpp"
#include "lang/lang_diagnostic.hpp"
#include "ui/ui_widget.hpp"

#include <optional>
#include <vector>

namespace ui {

struct BuildResult {
    std::optional<Widget> root;
    std::vector<StateInit> states;
    std::optional<lang::Diagnostic> error;
};

[[nodiscard]] BuildResult Build(const lang::Document& objDocument);

}
