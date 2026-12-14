#include "test_framework.hpp"

#include "lang/lang_lexer.hpp"
#include "lang/lang_parser.hpp"
#include "ui/ui_builder.hpp"
#include "ui/ui_format.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace {

using lang::TokenKind;

std::vector<TokenKind> Kinds(std::string_view svSource)
{
    const lang::LexResult objLexed = lang::Tokenize(svSource);
    if (objLexed.error) {
        throw xrtest::Failure{"unexpected lex error: " + objLexed.error->message, __FILE__, __LINE__};
    }
    std::vector<TokenKind> vecKinds;
    for (const lang::Token& objToken : objLexed.tokens) {
        vecKinds.push_back(objToken.kind);
    }
    return vecKinds;
}

lang::Diagnostic LexError(std::string_view svSource)
{
    const lang::LexResult objLexed = lang::Tokenize(svSource);
    if (!objLexed.error) {
        throw xrtest::Failure{"expected a lex error for: " + std::string{svSource}, __FILE__, __LINE__};
    }
    return *objLexed.error;
}

lang::Diagnostic ParseError(std::string_view svSource)
{
    const lang::ParseResult objParsed = lang::Parse(svSource);
    if (!objParsed.error) {
        throw xrtest::Failure{"expected a parse error for: " + std::string{svSource}, __FILE__, __LINE__};
    }
    return *objParsed.error;
}

lang::Diagnostic BuildError(std::string_view svSource)
{
    const lang::ParseResult objParsed = lang::Parse(svSource);
    if (objParsed.error) {
        throw xrtest::Failure{"unexpected parse error: " + objParsed.error->message, __FILE__, __LINE__};
    }
    const ui::BuildResult objBuilt = ui::Build(*objParsed.document);
    if (!objBuilt.error) {
        throw xrtest::Failure{"expected a build error for: " + std::string{svSource}, __FILE__, __LINE__};
    }
    return *objBuilt.error;
}

ui::Widget BuildOk(std::string_view svSource)
{
    const lang::ParseResult objParsed = lang::Parse(svSource);
    if (objParsed.error) {
        throw xrtest::Failure{"unexpected parse error: " + objParsed.error->message, __FILE__, __LINE__};
    }
    ui::BuildResult objBuilt = ui::Build(*objParsed.document);
    if (objBuilt.error) {
        throw xrtest::Failure{"unexpected build error: " + objBuilt.error->message, __FILE__, __LINE__};
    }
    return std::move(*objBuilt.root);
}

bool Has(const std::string& strText, std::string_view svNeedle)
{
    return strText.find(svNeedle) != std::string::npos;
}

}

XR_TEST(lang, lexer_tokenizes_every_kind_with_positions)
{
    const std::string_view svSource = "let a = #FFF\ntext { width: 50% ; value: {fps:%} ; x: $a ; s: \"hi\" ; n: -1.5px }";
    using enum lang::TokenKind;
    const std::vector<TokenKind> vecExpected{Identifier, Identifier, Equals, Color,  Identifier, LBrace, Identifier, Colon,     Percent,
                                          Semicolon,  Identifier, Colon,  Binding, Semicolon, Identifier, Colon,  Variable,  Semicolon,
                                          Identifier, Colon,      String, Semicolon, Identifier, Colon,   Number, RBrace,    End};
    XR_CHECK(Kinds(svSource) == vecExpected);

    const lang::LexResult objLexed = lang::Tokenize(svSource);
    XR_CHECK(objLexed.tokens[4].text == "text");
    XR_CHECK(objLexed.tokens[4].line == 2 && objLexed.tokens[4].column == 1);
    XR_CHECK(objLexed.tokens[3].color == 0xFFFFFFFFu);
    XR_CHECK_NEAR(objLexed.tokens[8].number, 50.0, 0.0);
    XR_CHECK(objLexed.tokens[12].text == "fps:%");
    XR_CHECK(objLexed.tokens[16].text == "a");
    XR_CHECK(objLexed.tokens[20].text == "hi");
    XR_CHECK_NEAR(objLexed.tokens[24].number, -1.5, 0.0);
    XR_CHECK(objLexed.tokens[24].line == 2 && objLexed.tokens[24].column == 59);
}

XR_TEST(lang, lexer_parses_color_forms)
{
    const auto fnColor = [](std::string_view svS) { return lang::Tokenize(svS).tokens.at(0).color; };
    XR_CHECK(fnColor("#1a2") == 0x11AA22FFu);
    XR_CHECK(fnColor("#1a2b") == 0x11AA22BBu);
    XR_CHECK(fnColor("#123456") == 0x123456FFu);
    XR_CHECK(fnColor("#0F1319EB") == 0x0F1319EBu);
}

XR_TEST(lang, lexer_skips_bom_and_comments)
{
    const lang::LexResult objLexed = lang::Tokenize("\xEF\xBB\xBF// line comment\n/* block\n */ row {}");
    XR_CHECK(!objLexed.error);
    XR_CHECK(objLexed.tokens.size() == 4);
    XR_CHECK(objLexed.tokens[0].text == "row");
    XR_CHECK(objLexed.tokens[0].line == 3 && objLexed.tokens[0].column == 5);
}

XR_TEST(lang, bindings_only_lex_in_value_position)
{
    using enum lang::TokenKind;
    XR_CHECK((Kinds("spacer{width:100}") == std::vector<TokenKind>{Identifier, LBrace, Identifier, Colon, Number, RBrace, End}));
    XR_CHECK((Kinds("a: {x} {y:2}") == std::vector<TokenKind>{Identifier, Colon, Binding, Binding, End}));
    XR_CHECK((Kinds("button{text:\"a\"}") == std::vector<TokenKind>{Identifier, LBrace, Identifier, Colon, String, RBrace, End}));
}

XR_TEST(lang, lexer_errors_report_line_and_column)
{
    lang::Diagnostic errD = LexError("text {\n  text: \"abc\n}");
    XR_CHECK(errD.line == 2 && errD.column == 9);
    XR_CHECK(Has(errD.message, "unterminated string"));

    errD = LexError("row { bg: #12345 }");
    XR_CHECK(errD.line == 1 && errD.column == 11);
    XR_CHECK(Has(errD.message, "3, 4, 6 or 8"));

    errD = LexError("row { @ }");
    XR_CHECK(errD.line == 1 && errD.column == 7);
    XR_CHECK(Has(errD.message, "'@'"));

    errD = LexError("button { on_click: set_theme(\"x\" }");
    XR_CHECK(errD.line == 1 && Has(errD.message, "missing ')'"));

    errD = LexError("row {}\n/* open");
    XR_CHECK(errD.line == 2 && errD.column == 1);

    errD = LexError("row { gap: 12abc }");
    XR_CHECK(Has(errD.message, "after number"));

    errD = LexError("row { bg: #12zz34 }");
    XR_CHECK(Has(errD.message, "invalid hex digit"));
}

XR_TEST(lang, parser_builds_nested_tree_with_constants_and_state)
{
    const lang::ParseResult objParsed = lang::Parse(R"(
let accent = #4F8CFF
state level = 0.5
state on = true
column {
  padding: 4 8
  bg: $accent; radius: 12
  row {
    text { text: "Hi {name}" }
    spacer {}
  }
  button { text: "Go"; on_click: go }
}
)");
    XR_CHECK(!objParsed.error);
    const lang::Document& objDoc = *objParsed.document;
    XR_CHECK(objDoc.states.size() == 2);
    XR_CHECK(objDoc.states[0].name == "level");
    XR_CHECK_NEAR(objDoc.states[0].value.number, 0.5, 0.0);
    XR_CHECK(objDoc.root.type == "column");
    XR_CHECK(objDoc.root.line == 5 && objDoc.root.column == 1);
    XR_CHECK(objDoc.root.properties.size() == 3);
    XR_CHECK(objDoc.root.Find("padding")->values.size() == 2);
    const lang::Property* pBg = objDoc.root.Find("bg");
    XR_CHECK(pBg && pBg->values[0].kind == lang::ValueKind::Color && pBg->values[0].color == 0x4F8CFFFFu);
    XR_CHECK(pBg->values[0].line == 7);
    XR_CHECK(objDoc.root.children.size() == 2);
    XR_CHECK(objDoc.root.children[0].children.size() == 2);
    XR_CHECK(objDoc.root.children[0].children[0].Find("text")->values[0].text == "Hi {name}");
    XR_CHECK(objDoc.root.children[1].Find("on_click")->values[0].kind == lang::ValueKind::Identifier);
}

XR_TEST(lang, parser_errors_point_at_the_problem)
{
    lang::Diagnostic errD = ParseError("column {\n  row {\n    text { text: \"x\" }\n");
    XR_CHECK(Has(errD.message, "close 'row' opened at line 2, column 3"));
    XR_CHECK(errD.line == 4);

    errD = ParseError("row { bg: $nope }");
    XR_CHECK(errD.line == 1 && errD.column == 11);
    XR_CHECK(Has(errD.message, "unknown constant '$nope'"));

    errD = ParseError("row {\n gap: 1\n gap: 2\n}");
    XR_CHECK(errD.line == 3 && errD.column == 2);
    XR_CHECK(Has(errD.message, "duplicate property 'gap'"));

    errD = ParseError("row { gap: }");
    XR_CHECK(errD.line == 1 && errD.column == 7);
    XR_CHECK(Has(errD.message, "no value"));

    errD = ParseError("row { gap: 1 radius: 2 }");
    XR_CHECK(errD.line == 1 && errD.column == 20);
    XR_CHECK(Has(errD.message, "missing ';' or newline before property 'radius'"));

    errD = ParseError("row {}\ncolumn {}");
    XR_CHECK(errD.line == 2 && errD.column == 1);
    XR_CHECK(Has(errD.message, "only one root element"));

    errD = ParseError("");
    XR_CHECK(Has(errD.message, "no root element"));

    errD = ParseError("row {} }");
    XR_CHECK(errD.line == 1 && errD.column == 8);

    errD = ParseError("row { text }");
    XR_CHECK(errD.line == 1 && errD.column == 12);
    XR_CHECK(Has(errD.message, "expected ':'"));

    errD = ParseError("let x = 1\nlet x = 2\nrow {}");
    XR_CHECK(errD.line == 2 && Has(errD.message, "already defined"));
}

XR_TEST(lang, builder_rejects_invalid_schema_with_positions)
{
    lang::Diagnostic errD = BuildError("column {\n  grid {}\n}");
    XR_CHECK(errD.line == 2 && errD.column == 3);
    XR_CHECK(Has(errD.message, "unknown element 'grid'"));

    errD = BuildError("text { colour: #fff }");
    XR_CHECK(errD.line == 1 && errD.column == 8);
    XR_CHECK(Has(errD.message, "unknown property 'colour' on 'text'"));

    errD = BuildError("row { bg: 12 }");
    XR_CHECK(errD.line == 1 && errD.column == 11);
    XR_CHECK(Has(errD.message, "expects a color"));

    errD = BuildError("text {\n  row {}\n}");
    XR_CHECK(errD.line == 2 && errD.column == 3);
    XR_CHECK(Has(errD.message, "cannot contain child elements"));

    errD = BuildError("button { checked: true }");
    XR_CHECK(Has(errD.message, "not supported on 'button'"));

    errD = BuildError("slider { min: 1; max: 1 }");
    XR_CHECK(Has(errD.message, "min < max"));

    errD = BuildError("row { padding: 1 2 3 }");
    XR_CHECK(Has(errD.message, "1, 2 or 4"));

    errD = BuildError("row { align: middle }");
    XR_CHECK(Has(errD.message, "expects one of"));

    errD = BuildError("text { font_size: 1 }");
    XR_CHECK(Has(errD.message, "between 4 and 200"));

    errD = BuildError("row { width: -5 }");
    XR_CHECK(Has(errD.message, "negative"));

    errD = BuildError("state x = #fff\nrow {}");
    XR_CHECK(errD.line == 1 && Has(errD.message, "state 'x'"));
}

XR_TEST(lang, builder_applies_styles_and_widget_defaults)
{
    const ui::Widget objRoot = BuildOk(R"(column {
  padding: 4 8
  gap: 6
  bg: #102030
  border: 2 #FF000080
  radius: 12
  opacity: {o}
  button { id: b; text: "Go"; width: fill; on_click: go }
  slider { id: s; value: 0.25; min: 0; max: 2; step: 0.25 }
  toggle { checked: true }
  spacer {}
})");
    XR_CHECK(objRoot.kind == ui::WidgetKind::Column);
    XR_CHECK_NEAR(objRoot.style.padding.top, 4.0, 0.0);
    XR_CHECK_NEAR(objRoot.style.padding.left, 8.0, 0.0);
    XR_CHECK_NEAR(objRoot.style.gap, 6.0, 0.0);
    XR_CHECK(objRoot.style.bg.has_value());
    XR_CHECK_NEAR(objRoot.style.bg->b, 48.0 / 255.0, 1e-6);
    XR_CHECK_NEAR(objRoot.style.borderWidth, 2.0, 0.0);
    XR_CHECK_NEAR(objRoot.style.borderColor.a, 128.0 / 255.0, 1e-6);
    XR_CHECK(objRoot.style.opacity.binding == "o");
    XR_CHECK(objRoot.children.size() == 4);

    const ui::Widget& objButton = objRoot.children[0];
    XR_CHECK(objButton.kind == ui::WidgetKind::Button && objButton.id == "b" && objButton.onClick == "go");
    XR_CHECK(objButton.style.width.mode == ui::Length::Mode::Fill);
    XR_CHECK(objButton.style.align == ui::Align::Center);
    XR_CHECK(objButton.style.bg.has_value());

    const ui::Widget& objSlider = objRoot.children[1];
    XR_CHECK_NEAR(objSlider.localValue, 0.25, 0.0);
    XR_CHECK_NEAR(objSlider.max, 2.0, 0.0);
    XR_CHECK_NEAR(objSlider.step, 0.25, 0.0);

    XR_CHECK_NEAR(objRoot.children[2].localValue, 1.0, 0.0);
    XR_CHECK_NEAR(objRoot.children[3].style.grow, 1.0, 0.0);
}

XR_TEST(lang, format_and_interpolation)
{
    XR_CHECK(ui::FormatValue(0.856, "%") == "86%");
    XR_CHECK(ui::FormatValue(72.0, "") == "72");
    XR_CHECK(ui::FormatValue(0.5, "") == "0.5");
    XR_CHECK(ui::FormatValue(1.0 / 3.0, "") == "0.33");
    XR_CHECK(ui::FormatValue(1.0 / 3.0, "3") == "0.333");
    XR_CHECK(ui::FormatValue(std::string{"txt"}, "%") == "txt");

    const ui::VarValue objA = 1.0;
    const ui::VarValue objB = 0.5;
    const auto fnLookup = [&](std::string_view svName) -> const ui::VarValue* {
        if (svName == "a") {
            return &objA;
        }
        return svName == "b" ? &objB : nullptr;
    };
    XR_CHECK(ui::Interpolate("{{a}} {a} {missing} {b:%} }} {open", fnLookup) == "{a} 1 -- 50% } {open");

    std::vector<std::string> vecNames;
    ui::CollectBindings("{x} and {y:%} but {{z}}", vecNames);
    XR_CHECK((vecNames == std::vector<std::string>{"x", "y"}));
}
