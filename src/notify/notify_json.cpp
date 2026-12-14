#include "notify/notify_json.hpp"

#include <charconv>
#include <cstdint>
#include <format>

namespace json {

namespace {

constexpr int kIMaxDepth = 32;

struct Failure {
    std::string m_strMessage;
};

class Parser {
public:
    explicit Parser(std::string_view svText) : m_svText(svText) {}

    Value Document()
    {
        if (m_svText.starts_with("\xEF\xBB\xBF")) {
            m_nPos = 3;
        }
        Value objV = Parse(0);
        SkipSpace();
        if (m_nPos != m_svText.size()) {
            Fail("unexpected trailing characters");
        }
        return objV;
    }

private:
    [[noreturn]] void Fail(std::string_view svWhat) const { throw Failure{std::format("{} at offset {}", svWhat, m_nPos)}; }

    void SkipSpace()
    {
        while (m_nPos < m_svText.size() && (m_svText[m_nPos] == ' ' || m_svText[m_nPos] == '\t' || m_svText[m_nPos] == '\n' || m_svText[m_nPos] == '\r')) {
            ++m_nPos;
        }
    }

    [[nodiscard]] char Peek() const { return m_nPos < m_svText.size() ? m_svText[m_nPos] : '\0'; }

    void Expect(char chC)
    {
        if (Peek() != chC) {
            Fail(std::format("expected '{}'", chC));
        }
        ++m_nPos;
    }

    void Literal(std::string_view svWord)
    {
        if (m_svText.substr(m_nPos, svWord.size()) != svWord) {
            Fail("invalid literal");
        }
        m_nPos += svWord.size();
    }

    Value Parse(int iDepth)
    {
        if (iDepth > kIMaxDepth) {
            Fail("nesting too deep");
        }
        SkipSpace();
        const char chC = Peek();
        if (chC == '{') {
            return ParseObject(iDepth);
        }
        if (chC == '[') {
            return ParseArray(iDepth);
        }
        if (chC == '"') {
            return Value{ParseString()};
        }
        if (chC == 't') {
            Literal("true");
            return Value{true};
        }
        if (chC == 'f') {
            Literal("false");
            return Value{false};
        }
        if (chC == 'n') {
            Literal("null");
            return Value{nullptr};
        }
        if (chC == '-' || (chC >= '0' && chC <= '9')) {
            return Value{ParseNumber()};
        }
        Fail(chC == '\0' ? "unexpected end of input" : "unexpected character");
    }

    Value ParseObject(int iDepth)
    {
        Expect('{');
        auto objObject = std::make_shared<Object>();
        SkipSpace();
        if (Peek() == '}') {
            ++m_nPos;
            return Value{objObject};
        }
        for (;;) {
            SkipSpace();
            if (Peek() != '"') {
                Fail("expected object key");
            }
            std::string strKey = ParseString();
            SkipSpace();
            Expect(':');
            (*objObject)[std::move(strKey)] = Parse(iDepth + 1);
            SkipSpace();
            if (Peek() == ',') {
                ++m_nPos;
                continue;
            }
            Expect('}');
            return Value{objObject};
        }
    }

    Value ParseArray(int iDepth)
    {
        Expect('[');
        auto objArray = std::make_shared<Array>();
        SkipSpace();
        if (Peek() == ']') {
            ++m_nPos;
            return Value{objArray};
        }
        for (;;) {
            objArray->push_back(Parse(iDepth + 1));
            SkipSpace();
            if (Peek() == ',') {
                ++m_nPos;
                continue;
            }
            Expect(']');
            return Value{objArray};
        }
    }

    double ParseNumber()
    {
        const std::size_t nStart = m_nPos;
        if (Peek() == '-') {
            ++m_nPos;
        }
        while (m_nPos < m_svText.size() && ((m_svText[m_nPos] >= '0' && m_svText[m_nPos] <= '9') || m_svText[m_nPos] == '.' || m_svText[m_nPos] == 'e' ||
                                       m_svText[m_nPos] == 'E' || m_svText[m_nPos] == '+' || m_svText[m_nPos] == '-')) {
            ++m_nPos;
        }
        double dValue = 0.0;
        const auto [pchEnd, errEc] = std::from_chars(m_svText.data() + nStart, m_svText.data() + m_nPos, dValue);
        if (errEc != std::errc{} || pchEnd != m_svText.data() + m_nPos) {
            m_nPos = nStart;
            Fail("invalid number");
        }
        return dValue;
    }

    std::uint32_t Hex4()
    {
        if (m_nPos + 4 > m_svText.size()) {
            Fail("truncated \\u escape");
        }
        std::uint32_t uV = 0;
        for (int iIndex = 0; iIndex < 4; ++iIndex) {
            const char chC = m_svText[m_nPos++];
            uV <<= 4;
            if (chC >= '0' && chC <= '9') {
                uV |= static_cast<std::uint32_t>(chC - '0');
            } else if (chC >= 'a' && chC <= 'f') {
                uV |= static_cast<std::uint32_t>(chC - 'a' + 10);
            } else if (chC >= 'A' && chC <= 'F') {
                uV |= static_cast<std::uint32_t>(chC - 'A' + 10);
            } else {
                Fail("invalid \\u escape");
            }
        }
        return uV;
    }

    static void AppendUtf8(std::string& strOut, std::uint32_t uCp)
    {
        if (uCp < 0x80) {
            strOut += static_cast<char>(uCp);
        } else if (uCp < 0x800) {
            strOut += static_cast<char>(0xC0 | (uCp >> 6));
            strOut += static_cast<char>(0x80 | (uCp & 0x3F));
        } else if (uCp < 0x10000) {
            strOut += static_cast<char>(0xE0 | (uCp >> 12));
            strOut += static_cast<char>(0x80 | ((uCp >> 6) & 0x3F));
            strOut += static_cast<char>(0x80 | (uCp & 0x3F));
        } else {
            strOut += static_cast<char>(0xF0 | (uCp >> 18));
            strOut += static_cast<char>(0x80 | ((uCp >> 12) & 0x3F));
            strOut += static_cast<char>(0x80 | ((uCp >> 6) & 0x3F));
            strOut += static_cast<char>(0x80 | (uCp & 0x3F));
        }
    }

    std::string ParseString()
    {
        Expect('"');
        std::string strOut;
        for (;;) {
            if (m_nPos >= m_svText.size()) {
                Fail("unterminated string");
            }
            const char chC = m_svText[m_nPos++];
            if (chC == '"') {
                return strOut;
            }
            if (static_cast<unsigned char>(chC) < 0x20) {
                Fail("control character in string");
            }
            if (chC != '\\') {
                strOut += chC;
                continue;
            }
            if (m_nPos >= m_svText.size()) {
                Fail("unterminated escape");
            }
            const char chE = m_svText[m_nPos++];
            switch (chE) {
            case '"': strOut += '"'; break;
            case '\\': strOut += '\\'; break;
            case '/': strOut += '/'; break;
            case 'b': strOut += '\b'; break;
            case 'f': strOut += '\f'; break;
            case 'n': strOut += '\n'; break;
            case 'r': strOut += '\r'; break;
            case 't': strOut += '\t'; break;
            case 'u': {
                std::uint32_t uCp = Hex4();
                if (uCp >= 0xD800 && uCp <= 0xDBFF && m_svText.substr(m_nPos, 2) == "\\u") {
                    m_nPos += 2;
                    const std::uint32_t uLow = Hex4();
                    if (uLow >= 0xDC00 && uLow <= 0xDFFF) {
                        uCp = 0x10000 + ((uCp - 0xD800) << 10) + (uLow - 0xDC00);
                    } else {
                        uCp = 0xFFFD;
                    }
                } else if (uCp >= 0xD800 && uCp <= 0xDFFF) {
                    uCp = 0xFFFD;
                }
                AppendUtf8(strOut, uCp);
                break;
            }
            default:
                Fail("invalid escape");
            }
        }
    }

    std::string_view m_svText;
    std::size_t m_nPos = 0;
};

}

ParseResult Parse(std::string_view svText)
{
    try {
        return {Parser{svText}.Document(), {}};
    } catch (const Failure& objF) {
        return {std::nullopt, objF.m_strMessage};
    }
}

const Value* Find(const Object& objObject, std::string_view svKey)
{
    const auto itIt = objObject.find(svKey);
    return itIt == objObject.end() ? nullptr : &itIt->second;
}

namespace {

void Escape(std::string& strOut, const std::string& strS)
{
    strOut += '"';
    for (const char chC : strS) {
        switch (chC) {
        case '"': strOut += "\\\""; break;
        case '\\': strOut += "\\\\"; break;
        case '\n': strOut += "\\n"; break;
        case '\r': strOut += "\\r"; break;
        case '\t': strOut += "\\t"; break;
        default:
            if (static_cast<unsigned char>(chC) < 0x20) {
                strOut += std::format("\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(chC)));
            } else {
                strOut += chC;
            }
        }
    }
    strOut += '"';
}

void Write(std::string& strOut, const Value& objV, int iIndent, int iDepth)
{
    const auto fnNewline = [&](int iD) {
        if (iIndent > 0) {
            strOut += '\n';
            strOut.append(static_cast<std::size_t>(iIndent * iD), ' ');
        }
    };
    if (std::holds_alternative<std::nullptr_t>(objV.data)) {
        strOut += "null";
    } else if (const bool* pB = objV.AsBool()) {
        strOut += *pB ? "true" : "false";
    } else if (const double* pN = objV.AsNumber()) {
        strOut += std::format("{}", *pN);
    } else if (const std::string* pS = objV.AsString()) {
        Escape(strOut, *pS);
    } else if (const Array* pA = objV.AsArray()) {
        strOut += '[';
        for (std::size_t nIndex = 0; nIndex < pA->size(); ++nIndex) {
            strOut += nIndex ? ", " : "";
            Write(strOut, (*pA)[nIndex], 0, iDepth + 1);
        }
        strOut += ']';
    } else if (const Object* pO = objV.AsObject()) {
        strOut += '{';
        bool bFirst = true;
        for (const auto& [objKey, objValue] : *pO) {
            strOut += bFirst ? "" : ",";
            bFirst = false;
            fnNewline(iDepth + 1);
            Escape(strOut, objKey);
            strOut += ": ";
            Write(strOut, objValue, iIndent, iDepth + 1);
        }
        if (!pO->empty()) {
            fnNewline(iDepth);
        }
        strOut += '}';
    }
}

}

std::string Serialize(const Value& objValue, int iIndent)
{
    std::string strOut;
    Write(strOut, objValue, iIndent, 0);
    return strOut;
}

Value MakeObject()
{
    return Value{std::make_shared<Object>()};
}

Value MakeArray()
{
    return Value{std::make_shared<Array>()};
}

Object& ObjectOf(Value& objValue)
{
    return *std::get<std::shared_ptr<Object>>(objValue.data);
}

Array& ArrayOf(Value& objValue)
{
    return *std::get<std::shared_ptr<Array>>(objValue.data);
}

}
