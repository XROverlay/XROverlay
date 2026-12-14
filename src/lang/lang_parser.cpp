#include "lang/lang_parser.hpp"

#include "lang/lang_lexer.hpp"

#include <format>
#include <map>
#include <utility>

namespace lang {

namespace {

constexpr int kIMaxDepth = 64;

struct ParseError {
    Diagnostic m_errDiagnostic;
};

[[nodiscard]] bool IsValueToken(TokenKind eKind) noexcept
{
    switch (eKind) {
    case TokenKind::Identifier:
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

class Parser final {
public:
    explicit Parser(std::vector<Token> vecTokens, const ParseOptions* pOptions = nullptr) : m_vecTokens(std::move(vecTokens)), m_pOptions(pOptions) {}

    ParseResult Run()
    {
        ParseResult objResult;
        try {
            objResult.document = ParseDocument();
        } catch (const ParseError& errE) {
            objResult.error = errE.m_errDiagnostic;
        }
        return objResult;
    }

    ThemeParseResult RunTheme(const TokenMap* pOverrides)
    {
        m_pOverrides = pOverrides;
        ThemeParseResult objResult;
        try {
            objResult.theme = ParseThemeFile();
        } catch (const ParseError& errE) {
            objResult.error = errE.m_errDiagnostic;
        }
        return objResult;
    }

private:
    [[nodiscard]] const Token& Peek(std::size_t nAhead = 0) const noexcept
    {
        const std::size_t nIndex = m_nPos + nAhead < m_vecTokens.size() ? m_nPos + nAhead : m_vecTokens.size() - 1;
        return m_vecTokens[nIndex];
    }

    const Token& Take() noexcept
    {
        const Token& objToken = m_vecTokens[m_nPos];
        if (m_nPos + 1 < m_vecTokens.size()) {
            ++m_nPos;
        }
        return objToken;
    }

    [[noreturn]] static void Fail(const Token& objAt, std::string strMessage)
    {
        throw ParseError{Diagnostic{objAt.line, objAt.column, std::move(strMessage)}};
    }

    const Token& Expect(TokenKind eKind, std::string_view svMessage)
    {
        if (Peek().kind != eKind) {
            Fail(Peek(), std::format("{}, found {}", svMessage, Describe(Peek())));
        }
        return Take();
    }

    void UseTheme(Document& objDocument, const Token& objAt, const std::string& strName)
    {
        if (!m_pOptions || !m_pOptions->resolveTheme) {
            Fail(objAt, std::format("theme '{}' cannot be loaded here (no theme folder)", strName));
        }
        std::string strError;
        const Theme* pTheme = m_pOptions->resolveTheme(strName, strError);
        if (!pTheme) {
            Fail(objAt, strError.empty() ? std::format("unknown theme '{}'", strName) : strError);
        }
        objDocument.theme = *pTheme;
        objDocument.themeName = strName;
        m_mapInherited = pTheme->tokens;
    }

    Theme ParseThemeFile()
    {
        Theme objTheme;
        while (Peek().kind != TokenKind::End) {
            const Token& objToken = Peek();
            if (objToken.kind == TokenKind::Semicolon) {
                Take();
            } else if (objToken.kind == TokenKind::Identifier && objToken.text == "theme" && Peek(1).kind == TokenKind::String) {
                Take();
                objTheme.name = Take().text;
            } else if (objToken.kind == TokenKind::Identifier && objToken.text == "let" && Peek(1).kind == TokenKind::Identifier) {
                ParseLet();
            } else if (objToken.kind == TokenKind::Identifier && Peek(1).kind == TokenKind::Colon) {
                const Token& objName = Take();
                Take();
                if (m_mapConstants.contains(objName.text)) {
                    Fail(objName, std::format("token '{}' is already defined", objName.text));
                }
                Value objValue = ParseValue(std::format("token '{}'", objName.text));
                if (m_pOverrides) {
                    if (const auto itIt = m_pOverrides->find(objName.text); itIt != m_pOverrides->end()) {
                        objValue = itIt->second;
                    }
                }
                m_mapConstants[objName.text] = std::move(objValue);
            } else if (objToken.kind == TokenKind::Identifier && Peek(1).kind == TokenKind::LBrace) {
                Element objElement = ParseElement(0);
                if (!objElement.children.empty()) {
                    Fail(objToken, std::format("theme defaults for '{}' can only set properties, not child elements", objElement.type));
                }
                objTheme.defaults.push_back(std::move(objElement));
            } else {
                Fail(objToken, std::format("expected 'theme \"name\"', a token like 'accent: #4F8CFF' or widget defaults like 'button {{ ... }}', found {}",
                                        Describe(objToken)));
            }
        }
        if (m_pOverrides) {
            for (const auto& [objKey, objValue] : *m_pOverrides) {
                m_mapConstants.try_emplace(objKey, objValue);
            }
        }
        objTheme.tokens = std::move(m_mapConstants);
        return objTheme;
    }

    Document ParseDocument()
    {
        Document objDocument;
        bool bHasRoot = false;
        if (m_pOptions && !m_pOptions->forcedTheme.empty()) {
            UseTheme(objDocument, Peek(), m_pOptions->forcedTheme);
        }
        while (Peek().kind != TokenKind::End) {
            const Token& objToken = Peek();
            if (objToken.kind == TokenKind::Directive) {
                if (objToken.text != "theme") {
                    Fail(objToken, std::format("unknown directive '@{}' (expected @theme \"name\")", objToken.text));
                }
                if (bHasRoot || !m_mapConstants.empty() || !objDocument.states.empty()) {
                    Fail(objToken, "'@theme' must come before any let, state or element");
                }
                const Token& objAt = Take();
                const Token& objName = Expect(TokenKind::String, "expected a theme name in quotes after '@theme'");
                if (!objDocument.theme) {
                    UseTheme(objDocument, objAt, objName.text);
                }
            } else if (objToken.kind == TokenKind::Identifier && objToken.text == "let" && Peek(1).kind == TokenKind::Identifier) {
                ParseLet();
            } else if (objToken.kind == TokenKind::Identifier && objToken.text == "state" && Peek(1).kind == TokenKind::Identifier) {
                objDocument.states.push_back(ParseState(objDocument));
            } else if (objToken.kind == TokenKind::Identifier) {
                if (bHasRoot) {
                    Fail(objToken, std::format("only one root element is allowed; '{}' was already declared at line {}", objDocument.root.type,
                                            objDocument.root.line));
                }
                objDocument.root = ParseElement(0);
                bHasRoot = true;
            } else {
                Fail(objToken, std::format("expected 'let', 'state' or a root element, found {}", Describe(objToken)));
            }
        }
        if (!bHasRoot) {
            Fail(Peek(), "layout has no root element (for example: column { ... })");
        }
        return objDocument;
    }

    void ParseLet()
    {
        Take();
        const Token& objName = Take();
        if (m_mapConstants.contains(objName.text)) {
            Fail(objName, std::format("constant '${}' is already defined", objName.text));
        }
        Expect(TokenKind::Equals, std::format("expected '=' after 'let {}'", objName.text));
        m_mapConstants[objName.text] = ParseValue(std::format("'let {}'", objName.text));
    }

    StateDecl ParseState(const Document& objDocument)
    {
        Take();
        const Token& objName = Take();
        for (const StateDecl& objExisting : objDocument.states) {
            if (objExisting.name == objName.text) {
                Fail(objName, std::format("state '{}' is already declared at line {}", objName.text, objExisting.line));
            }
        }
        Expect(TokenKind::Equals, std::format("expected '=' after 'state {}'", objName.text));
        StateDecl objDecl;
        objDecl.name = objName.text;
        objDecl.line = objName.line;
        objDecl.column = objName.column;
        objDecl.value = ParseValue(std::format("'state {}'", objName.text));
        return objDecl;
    }

    Element ParseElement(int iDepth)
    {
        const Token& objTypeToken = Take();
        if (iDepth >= kIMaxDepth) {
            Fail(objTypeToken, std::format("elements are nested more than {} levels deep", kIMaxDepth));
        }
        Element objElement;
        objElement.type = objTypeToken.text;
        objElement.line = objTypeToken.line;
        objElement.column = objTypeToken.column;
        Expect(TokenKind::LBrace, std::format("expected '{{' after element '{}'", objElement.type));

        for (;;) {
            const Token& objToken = Peek();
            switch (objToken.kind) {
            case TokenKind::RBrace:
                Take();
                return objElement;
            case TokenKind::End:
                Fail(objToken, std::format("missing '}}' to close '{}' opened at line {}, column {}", objElement.type, objElement.line, objElement.column));
            case TokenKind::Semicolon:
                Take();
                continue;
            case TokenKind::Identifier: {
                const Token& objNext = Peek(1);
                if (objNext.kind == TokenKind::Colon) {
                    ParseProperty(objElement);
                } else if (objNext.kind == TokenKind::LBrace) {
                    objElement.children.push_back(ParseElement(iDepth + 1));
                } else {
                    Fail(objNext, std::format("expected ':' after property '{0}' or '{{' after element '{0}', found {1}", objToken.text, Describe(objNext)));
                }
                continue;
            }
            default:
                Fail(objToken, std::format("expected a property or child element inside '{}', found {}", objElement.type, Describe(objToken)));
            }
        }
    }

    void ParseProperty(Element& objElement)
    {
        const Token& objNameToken = Take();
        const Token& objColon = Take();
        if (const Property* pExisting = objElement.Find(objNameToken.text)) {
            Fail(objNameToken, std::format("duplicate property '{}' (first set at line {})", objNameToken.text, pExisting->line));
        }

        Property objProperty;
        objProperty.name = objNameToken.text;
        objProperty.line = objNameToken.line;
        objProperty.column = objNameToken.column;

        int iLastLine = objColon.line;
        for (;;) {
            const Token& objToken = Peek();
            if (objToken.kind == TokenKind::Semicolon) {
                Take();
                break;
            }
            if (objToken.kind == TokenKind::RBrace || objToken.kind == TokenKind::End) {
                break;
            }
            if (!objProperty.values.empty() && objToken.line != iLastLine) {
                break;
            }
            if (objToken.kind == TokenKind::Colon && !objProperty.values.empty()) {
                Fail(objToken, std::format("missing ';' or newline before property '{}'", objProperty.values.back().text));
            }
            if (!IsValueToken(objToken.kind)) {
                Fail(objToken, std::format("expected a value for property '{}', found {}", objProperty.name, Describe(objToken)));
            }
            iLastLine = objToken.line;
            objProperty.values.push_back(ParseValue(std::format("property '{}'", objProperty.name)));
        }
        if (objProperty.values.empty()) {
            Fail(objNameToken, std::format("property '{}' has no value", objProperty.name));
        }
        objElement.properties.push_back(std::move(objProperty));
    }

    Value ParseValue(std::string_view svContext)
    {
        const Token& objToken = Peek();
        Value objValue;
        objValue.line = objToken.line;
        objValue.column = objToken.column;
        objValue.text = objToken.text;
        switch (objToken.kind) {
        case TokenKind::Number:
            objValue.kind = ValueKind::Number;
            objValue.number = objToken.number;
            break;
        case TokenKind::Percent:
            objValue.kind = ValueKind::Percent;
            objValue.number = objToken.number;
            break;
        case TokenKind::String:
            objValue.kind = ValueKind::String;
            break;
        case TokenKind::Color:
            objValue.kind = ValueKind::Color;
            objValue.color = objToken.color;
            break;
        case TokenKind::Identifier:
            objValue.kind = ValueKind::Identifier;
            break;
        case TokenKind::Binding:
            objValue.kind = ValueKind::Binding;
            break;
        case TokenKind::Variable: {
            const Value* pFound = nullptr;
            if (const auto itIt = m_mapConstants.find(objToken.text); itIt != m_mapConstants.end()) {
                pFound = &itIt->second;
            } else if (const auto itJt = m_mapInherited.find(objToken.text); itJt != m_mapInherited.end()) {
                pFound = &itJt->second;
            }
            if (!pFound) {
                Fail(objToken, std::format("unknown constant '${0}' (declare it with 'let {0} = ...' or add it to the theme)", objToken.text));
            }
            objValue = *pFound;
            objValue.line = objToken.line;
            objValue.column = objToken.column;
            break;
        }
        default:
            Fail(objToken, std::format("expected a value for {}, found {}", svContext, Describe(objToken)));
        }
        Take();
        return objValue;
    }

    std::vector<Token> m_vecTokens;
    std::size_t m_nPos = 0;
    std::map<std::string, Value, std::less<>> m_mapConstants;
    std::map<std::string, Value, std::less<>> m_mapInherited;
    const ParseOptions* m_pOptions = nullptr;
    const TokenMap* m_pOverrides = nullptr;
};

}

ParseResult Parse(std::string_view svSource, const ParseOptions& objOptions)
{
    LexResult objLexed = Tokenize(svSource);
    if (objLexed.error) {
        return ParseResult{std::nullopt, objLexed.error};
    }
    return Parser{std::move(objLexed.tokens), &objOptions}.Run();
}

ThemeParseResult ParseTheme(std::string_view svSource, const TokenMap* pOverrides)
{
    LexResult objLexed = Tokenize(svSource);
    if (objLexed.error) {
        return ThemeParseResult{std::nullopt, objLexed.error};
    }
    return Parser{std::move(objLexed.tokens)}.RunTheme(pOverrides);
}

}
