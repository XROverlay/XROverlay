#pragma once

#include "lang/lang_diagnostic.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lang {

enum class TokenKind {
    Identifier,
    Number,
    Percent,
    String,
    Color,
    Binding,
    Variable,
    Directive,
    LBrace,
    RBrace,
    Colon,
    Semicolon,
    Equals,
    End,
};

struct Token {
    TokenKind kind = TokenKind::End;
    std::string text;
    double number = 0.0;
    std::uint32_t color = 0;
    int line = 1;
    int column = 1;
};

struct LexResult {
    std::vector<Token> tokens;
    std::optional<Diagnostic> error;
};

[[nodiscard]] LexResult Tokenize(std::string_view svSource);

[[nodiscard]] std::string Describe(const Token& objToken);

}
