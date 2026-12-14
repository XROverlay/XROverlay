#pragma once

#include <format>
#include <string>
#include <string_view>

namespace lang {

struct Diagnostic {
    int line = 0;
    int column = 0;
    std::string message;
};

[[nodiscard]] inline std::string FormatDiagnostic(std::string_view svSource, const Diagnostic& errDiagnostic)
{
    if (errDiagnostic.line <= 0) {
        return std::format("{}: error: {}", svSource, errDiagnostic.message);
    }
    return std::format("{}:{}:{}: error: {}", svSource, errDiagnostic.line, errDiagnostic.column, errDiagnostic.message);
}

}
