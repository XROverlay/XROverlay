#pragma once

#include <span>
#include <string>
#include <string_view>

namespace app {

enum class RunMode {
    Vr,
    Preview,
};

struct Options {
    RunMode mode = RunMode::Vr;
    bool wristTest = false;
    bool world = false;
    bool showHelp = false;
    std::string layoutPath;
    std::string theme;
};

struct ParseResult {
    Options options;
    std::string error;

    [[nodiscard]] bool Ok() const noexcept { return error.empty(); }
};

[[nodiscard]] ParseResult ParseCommandLine(std::span<const std::string_view> spArgs);

[[nodiscard]] std::string_view Usage() noexcept;

}
