#pragma once

#include "lang/lang_ast.hpp"
#include "lang/lang_diagnostic.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace lang {

struct ParseResult {
    std::optional<Document> document;
    std::optional<Diagnostic> error;
};

using ThemeResolver = std::function<const Theme*(std::string_view svName, std::string& strError)>;

struct ParseOptions {
    ThemeResolver resolveTheme;
    std::string forcedTheme;
};

struct ThemeParseResult {
    std::optional<Theme> theme;
    std::optional<Diagnostic> error;
};

[[nodiscard]] ParseResult Parse(std::string_view svSource, const ParseOptions& objOptions = {});
using TokenMap = std::map<std::string, Value, std::less<>>;

[[nodiscard]] ThemeParseResult ParseTheme(std::string_view svSource, const TokenMap* pOverrides = nullptr);

}
