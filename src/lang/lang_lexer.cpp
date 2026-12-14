#include "lang/lang_lexer.hpp"

#include <charconv>
#include <format>

namespace lang {

namespace {

[[nodiscard]] bool IsAlpha(char chC) noexcept
{
    return (chC >= 'a' && chC <= 'z') || (chC >= 'A' && chC <= 'Z');
}

[[nodiscard]] bool IsDigit(char chC) noexcept
{
    return chC >= '0' && chC <= '9';
}

[[nodiscard]] bool IsIdentStart(char chC) noexcept
{
    return IsAlpha(chC) || chC == '_';
}

[[nodiscard]] bool IsIdentChar(char chC) noexcept
{
    return IsIdentStart(chC) || IsDigit(chC);
}

[[nodiscard]] int HexValue(char chC) noexcept
{
    if (IsDigit(chC)) {
        return chC - '0';
    }
    if (chC >= 'a' && chC <= 'f') {
        return chC - 'a' + 10;
    }
    if (chC >= 'A' && chC <= 'F') {
        return chC - 'A' + 10;
    }
    return -1;
}

struct LexError {
    Diagnostic m_errDiagnostic;
};

class Lexer final {
public:
    explicit Lexer(std::string_view svSource) : m_svSrc(svSource)
    {
        if (m_svSrc.starts_with("\xEF\xBB\xBF")) {
            m_nPos = 3;
        }
    }

    LexResult Run()
    {
        LexResult objResult;
        try {
            for (;;) {
                SkipTrivia();
                if (AtEnd()) {
                    objResult.tokens.push_back(Token{TokenKind::End, {}, 0.0, 0, m_iLine, m_iColumn});
                    return objResult;
                }
                objResult.tokens.push_back(Next());
                m_eLastKind = objResult.tokens.back().kind;
            }
        } catch (const LexError& errE) {
            objResult.error = errE.m_errDiagnostic;
            objResult.tokens.clear();
        }
        return objResult;
    }

private:
    [[nodiscard]] bool AtEnd() const noexcept { return m_nPos >= m_svSrc.size(); }
    [[nodiscard]] char Peek(std::size_t nAhead = 0) const noexcept { return m_nPos + nAhead < m_svSrc.size() ? m_svSrc[m_nPos + nAhead] : '\0'; }

    void Advance() noexcept
    {
        if (m_svSrc[m_nPos] == '\n') {
            ++m_iLine;
            m_iColumn = 1;
        } else {
            ++m_iColumn;
        }
        ++m_nPos;
    }

    [[noreturn]] static void Fail(int iLine, int iColumn, std::string strMessage)
    {
        throw LexError{Diagnostic{iLine, iColumn, std::move(strMessage)}};
    }

    void SkipTrivia()
    {
        while (!AtEnd()) {
            const char chC = Peek();
            if (chC == ' ' || chC == '\t' || chC == '\r' || chC == '\n') {
                Advance();
            } else if (chC == '/' && Peek(1) == '/') {
                while (!AtEnd() && Peek() != '\n') {
                    Advance();
                }
            } else if (chC == '/' && Peek(1) == '*') {
                const int iLine = m_iLine;
                const int iColumn = m_iColumn;
                Advance();
                Advance();
                while (!(Peek() == '*' && Peek(1) == '/')) {
                    if (AtEnd()) {
                        Fail(iLine, iColumn, "unterminated block comment");
                    }
                    Advance();
                }
                Advance();
                Advance();
            } else {
                return;
            }
        }
    }

    Token Make(TokenKind eKind, int iLine, int iColumn, std::string strText = {}) const
    {
        Token objToken;
        objToken.kind = eKind;
        objToken.text = std::move(strText);
        objToken.line = iLine;
        objToken.column = iColumn;
        return objToken;
    }

    Token Next()
    {
        const int iLine = m_iLine;
        const int iColumn = m_iColumn;
        const char chC = Peek();

        switch (chC) {
        case '{':
            if (auto optBinding = BindingAllowed() ? TryBinding() : std::nullopt; optBinding) {
                return Make(TokenKind::Binding, iLine, iColumn, std::move(*optBinding));
            }
            Advance();
            return Make(TokenKind::LBrace, iLine, iColumn, "{");
        case '}':
            Advance();
            return Make(TokenKind::RBrace, iLine, iColumn, "}");
        case ':':
            Advance();
            return Make(TokenKind::Colon, iLine, iColumn, ":");
        case ';':
            Advance();
            return Make(TokenKind::Semicolon, iLine, iColumn, ";");
        case '=':
            Advance();
            return Make(TokenKind::Equals, iLine, iColumn, "=");
        case '"':
            return LexString(iLine, iColumn);
        case '#':
            return LexColor(iLine, iColumn);
        case '$':
        case '@':
            return LexName(iLine, iColumn);
        default:
            break;
        }

        if (IsDigit(chC) || ((chC == '-' || chC == '.') && (IsDigit(Peek(1)) || (Peek(1) == '.' && IsDigit(Peek(2)))))) {
            return LexNumber(iLine, iColumn);
        }
        if (IsIdentStart(chC)) {
            std::string strText;
            while (!AtEnd() && IsIdentChar(Peek())) {
                strText.push_back(Peek());
                Advance();
            }
            if (!AtEnd() && Peek() == '(') {
                bool bQuoted = false;
                for (;;) {
                    if (AtEnd() || Peek() == '\n') {
                        Fail(iLine, iColumn, std::format("missing ')' to close '{}('", strText));
                    }
                    const char chCh = Peek();
                    strText.push_back(chCh);
                    Advance();
                    if (chCh == '"') {
                        bQuoted = !bQuoted;
                    } else if (chCh == ')' && !bQuoted) {
                        break;
                    }
                }
            }
            return Make(TokenKind::Identifier, iLine, iColumn, std::move(strText));
        }

        const auto byCode = static_cast<unsigned char>(chC);
        if (byCode < 0x20 || byCode >= 0x7F) {
            Fail(iLine, iColumn, std::format("unexpected character (byte 0x{:02X})", static_cast<unsigned>(byCode)));
        }
        Fail(iLine, iColumn, std::format("unexpected character '{}'", chC));
    }

    [[nodiscard]] bool BindingAllowed() const noexcept
    {
        switch (m_eLastKind) {
        case TokenKind::Colon:
        case TokenKind::Equals:
        case TokenKind::Number:
        case TokenKind::Percent:
        case TokenKind::String:
        case TokenKind::Color:
        case TokenKind::Binding:
        case TokenKind::Variable:
            return true;
        default:
            return false;
        }
    }

    std::optional<std::string> TryBinding()
    {
        std::size_t nIndex = m_nPos + 1;
        if (nIndex >= m_svSrc.size() || !IsIdentStart(m_svSrc[nIndex])) {
            return std::nullopt;
        }
        while (nIndex < m_svSrc.size() && IsIdentChar(m_svSrc[nIndex])) {
            ++nIndex;
        }
        if (nIndex < m_svSrc.size() && m_svSrc[nIndex] == ':') {
            ++nIndex;
            while (nIndex < m_svSrc.size() && (IsIdentChar(m_svSrc[nIndex]) || m_svSrc[nIndex] == '%' || m_svSrc[nIndex] == '.')) {
                ++nIndex;
            }
        }
        if (nIndex >= m_svSrc.size() || m_svSrc[nIndex] != '}') {
            return std::nullopt;
        }
        std::string strText{m_svSrc.substr(m_nPos + 1, nIndex - m_nPos - 1)};
        while (m_nPos <= nIndex) {
            Advance();
        }
        return strText;
    }

    Token LexString(int iLine, int iColumn)
    {
        Advance();
        std::string strText;
        for (;;) {
            if (AtEnd() || Peek() == '\n') {
                Fail(iLine, iColumn, "unterminated string literal");
            }
            const char chC = Peek();
            if (chC == '"') {
                Advance();
                break;
            }
            if (chC == '\\') {
                const int iEscLine = m_iLine;
                const int iEscColumn = m_iColumn;
                Advance();
                const char chE = Peek();
                switch (chE) {
                case '"':
                    strText.push_back('"');
                    break;
                case '\\':
                    strText.push_back('\\');
                    break;
                case 'n':
                    strText.push_back('\n');
                    break;
                case 't':
                    strText.push_back('\t');
                    break;
                default:
                    Fail(iEscLine, iEscColumn, "unknown escape sequence in string (use \\\" \\\\ \\n or \\t)");
                }
                Advance();
                continue;
            }
            strText.push_back(chC);
            Advance();
        }
        return Make(TokenKind::String, iLine, iColumn, std::move(strText));
    }

    Token LexColor(int iLine, int iColumn)
    {
        Advance();
        std::string strDigits;
        while (!AtEnd() && IsIdentChar(Peek())) {
            if (HexValue(Peek()) < 0) {
                Fail(m_iLine, m_iColumn, std::format("invalid hex digit '{}' in color", Peek()));
            }
            strDigits.push_back(Peek());
            Advance();
        }
        std::uint32_t uR = 0;
        std::uint32_t uG = 0;
        std::uint32_t uB = 0;
        std::uint32_t uA = 255;
        const auto fnPair = [&](std::size_t nIndex) { return static_cast<std::uint32_t>(HexValue(strDigits[nIndex]) * 16 + HexValue(strDigits[nIndex + 1])); };
        const auto fnSingle = [&](std::size_t nIndex) { return static_cast<std::uint32_t>(HexValue(strDigits[nIndex]) * 17); };
        switch (strDigits.size()) {
        case 3:
        case 4:
            uR = fnSingle(0);
            uG = fnSingle(1);
            uB = fnSingle(2);
            uA = strDigits.size() == 4 ? fnSingle(3) : 255;
            break;
        case 6:
        case 8:
            uR = fnPair(0);
            uG = fnPair(2);
            uB = fnPair(4);
            uA = strDigits.size() == 8 ? fnPair(6) : 255;
            break;
        default:
            Fail(iLine, iColumn, std::format("color '#{}' must have 3, 4, 6 or 8 hex digits", strDigits));
        }
        Token objToken = Make(TokenKind::Color, iLine, iColumn, "#" + strDigits);
        objToken.color = (uR << 24) | (uG << 16) | (uB << 8) | uA;
        return objToken;
    }

    Token LexName(int iLine, int iColumn)
    {
        const bool bDirective = Peek() == '@';
        Advance();
        if (!IsIdentStart(Peek())) {
            Fail(iLine, iColumn, bDirective ? "expected a directive name after '@', like @theme" : "expected a variable name after '$'");
        }
        std::string strText;
        while (!AtEnd() && IsIdentChar(Peek())) {
            strText.push_back(Peek());
            Advance();
        }
        return Make(bDirective ? TokenKind::Directive : TokenKind::Variable, iLine, iColumn, std::move(strText));
    }

    Token LexNumber(int iLine, int iColumn)
    {
        const std::size_t nStart = m_nPos;
        if (Peek() == '-') {
            Advance();
        }
        bool bSeenDot = false;
        while (!AtEnd() && (IsDigit(Peek()) || (Peek() == '.' && !bSeenDot))) {
            bSeenDot = bSeenDot || Peek() == '.';
            Advance();
        }
        const std::string_view svLiteral = m_svSrc.substr(nStart, m_nPos - nStart);
        double dValue = 0.0;
        const auto [pchPtr, errEc] = std::from_chars(svLiteral.data(), svLiteral.data() + svLiteral.size(), dValue);
        if (errEc != std::errc{} || pchPtr != svLiteral.data() + svLiteral.size()) {
            Fail(iLine, iColumn, std::format("invalid number '{}'", svLiteral));
        }

        TokenKind eKind = TokenKind::Number;
        if (Peek() == '%') {
            Advance();
            eKind = TokenKind::Percent;
        } else if (Peek() == 'p' && Peek(1) == 'x' && !IsIdentChar(Peek(2))) {
            Advance();
            Advance();
        }
        if (IsIdentChar(Peek())) {
            Fail(m_iLine, m_iColumn, std::format("unexpected '{}' after number '{}'", Peek(), svLiteral));
        }
        Token objToken = Make(eKind, iLine, iColumn, std::string{svLiteral});
        objToken.number = dValue;
        return objToken;
    }

    std::string_view m_svSrc;
    std::size_t m_nPos = 0;
    int m_iLine = 1;
    int m_iColumn = 1;
    TokenKind m_eLastKind = TokenKind::End;
};

}

LexResult Tokenize(std::string_view svSource)
{
    return Lexer{svSource}.Run();
}

std::string Describe(const Token& objToken)
{
    switch (objToken.kind) {
    case TokenKind::Identifier:
        return std::format("'{}'", objToken.text);
    case TokenKind::Number:
        return std::format("number {}", objToken.text);
    case TokenKind::Percent:
        return std::format("percentage {}%", objToken.text);
    case TokenKind::String:
        return std::format("string \"{}\"", objToken.text);
    case TokenKind::Color:
        return std::format("color {}", objToken.text);
    case TokenKind::Binding:
        return std::format("binding {{{}}}", objToken.text);
    case TokenKind::Variable:
        return std::format("variable ${}", objToken.text);
    case TokenKind::Directive:
        return std::format("directive @{}", objToken.text);
    case TokenKind::LBrace:
        return "'{'";
    case TokenKind::RBrace:
        return "'}'";
    case TokenKind::Colon:
        return "':'";
    case TokenKind::Semicolon:
        return "';'";
    case TokenKind::Equals:
        return "'='";
    case TokenKind::End:
        break;
    }
    return "end of file";
}

}
