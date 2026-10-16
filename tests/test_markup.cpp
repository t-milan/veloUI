#include <velo/Markup.h>
#include <velo/Theme.h>

#include <check.h>

#include <string>
#include <string_view>

using velo::MarkupParser;

TEST_CASE(parses_nested_elements_and_attributes) {
    auto root = MarkupParser::parse(R"xaml(
        <Window title="Demo" width="440">
            <StackPanel id="root" padding="28">
                <Label id="a" text="Status: Idle (0 cycles completed)" />
                <Button id="b" text="Go" />
            </StackPanel>
        </Window>
    )xaml");

    CHECK_EQ(root.tag, std::string("Window"));
    CHECK_EQ(root.attr("title"), std::string("Demo"));
    CHECK_EQ(root.attr("width"), std::string("440"));
    CHECK_EQ(root.children.size(), size_t{1});

    const auto& panel = root.children[0];
    CHECK_EQ(panel.tag, std::string("StackPanel"));
    CHECK_EQ(panel.attr("padding"), std::string("28"));
    CHECK_EQ(panel.children.size(), size_t{2});
    if (panel.children.size() == 2) {
        CHECK_EQ(panel.children[0].attr("text"), std::string("Status: Idle (0 cycles completed)"));
        CHECK_EQ(panel.children[1].tag, std::string("Button"));
    }
}

TEST_CASE(self_closing_tag_without_attributes) {
    auto node = MarkupParser::parse("<Label/>");
    CHECK_EQ(node.tag, std::string("Label"));
    CHECK(node.attributes.empty());
    CHECK(node.children.empty());
}

TEST_CASE(tolerates_whitespace_around_equals) {
    auto node = MarkupParser::parse(R"(<Label text = "hi" color="#FFFFFF" />)");
    CHECK_EQ(node.attr("text"), std::string("hi"));
    CHECK_EQ(node.attr("color"), std::string("#FFFFFF"));
}

TEST_CASE(missing_attribute_returns_default) {
    auto node = MarkupParser::parse(R"(<Button id="x" />)");
    CHECK_EQ(node.attr("text"), std::string());
    CHECK_EQ(node.attr("text", "fallback"), std::string("fallback"));
}

namespace {

// What parsing markup throws, as "line L, column C: message"; "none" if it parses
std::string parseError(std::string_view markup) {
    try {
        MarkupParser::parse(markup);
    } catch (const velo::MarkupError& error) {
        return error.what();
    }
    return "none";
}

} // namespace

TEST_CASE(elements_know_where_they_start) {
    auto root = MarkupParser::parse("<Window>\n    <StackPanel>\n\t<Label />  <Button />\n    </StackPanel>\n</Window>");
    CHECK_EQ(root.line, 1);
    CHECK_EQ(root.column, 1);
    const auto& panel = root.children[0];
    CHECK_EQ(panel.line, 2);
    CHECK_EQ(panel.column, 5);
    CHECK_EQ(panel.children[0].line, 3);
    CHECK_EQ(panel.children[0].column, 2); // A tab is one column
    CHECK_EQ(panel.children[1].column, 13);
}

TEST_CASE(comments_are_skipped) {
    auto root = MarkupParser::parse("<!-- a --> <Window><!-- <Label /> --><Label /> <!-- c --></Window><!-- d -->");
    CHECK_EQ(root.tag, std::string("Window"));
    CHECK_EQ(root.children.size(), size_t{1});
    CHECK_EQ(parseError("<Window><!-- oops </Window>"), std::string("line 1, column 9: the comment is not closed with '-->'"));
}

TEST_CASE(markup_without_a_root_element_is_an_error) {
    CHECK_EQ(parseError(""), std::string("line 1, column 1: the markup has no root element"));
    CHECK_EQ(parseError("  \n  <!-- only -->"), std::string("line 2, column 16: the markup has no root element"));
    CHECK_EQ(parseError("   just text"), std::string("line 1, column 4: expected '<' to start the root element, found 'j'"));
    CHECK_EQ(parseError("< Label />"), std::string("line 1, column 2: expected an element name after '<', found ' '"));
}

TEST_CASE(content_after_the_root_element_is_an_error) {
    CHECK_EQ(parseError("<Window /><Window />"), std::string("line 1, column 11: only one root element is allowed"));
    CHECK_EQ(parseError("<Window /> x"), std::string("line 1, column 12: expected nothing after the root element, found 'x'"));
}

TEST_CASE(malformed_attributes_are_errors) {
    // These used to loop forever
    CHECK_EQ(parseError("<Label text='hi' />"),
             std::string("line 1, column 13: the value of attribute 'text' must be in double quotes, found '''"));
    CHECK_EQ(parseError(R"(<Label text="a" / >)"),
             std::string("line 1, column 17: expected an attribute name, '>' or '/>' in <Label>, found '/'"));

    CHECK_EQ(parseError("<Label width=40 />"),
             std::string("line 1, column 14: the value of attribute 'width' must be in double quotes, found '4'"));
    CHECK_EQ(parseError(R"(<Label text "hi" />)"), std::string("line 1, column 13: expected '=' after attribute 'text', found '\"'"));
    CHECK_EQ(parseError(R"(<Label text="hi />)"), std::string("line 1, column 13: the value of attribute 'text' is not closed with '\"'"));
    CHECK_EQ(parseError(R"(<Label text="a" text="b" />)"), std::string("line 1, column 17: attribute 'text' appears twice in <Label>"));
    CHECK_EQ(parseError(R"(<Label text="a")"),
             std::string("line 1, column 1: <Label> is not closed: the markup ends inside its start tag"));
}

TEST_CASE(columns_count_characters) {
    CHECK_EQ(parseError("<Label text=\"\xC3\xA9\" / >"), // "é" is two bytes
             std::string("line 1, column 17: expected an attribute name, '>' or '/>' in <Label>, found '/'"));
    CHECK_EQ(parseError("<Label>\xC3\xA9</Label>"),
             std::string("line 1, column 8: text between tags is not supported (inside <Label>); use an attribute such as text=\"...\""));
}

TEST_CASE(mismatched_and_missing_end_tags_are_errors) {
    CHECK_EQ(parseError("<Window>\n    <StackPanel>\n    </Grid>\n</Window>"),
             std::string("line 3, column 5: expected </StackPanel> to close the <StackPanel> at line 2, column 5, found </Grid>"));
    CHECK_EQ(parseError("<Window>\n    <Label />"),
             std::string("line 1, column 1: <Window> is not closed: the markup ends before </Window>"));
    CHECK_EQ(parseError("<Window></Window"), std::string("line 1, column 17: expected '>' to end </Window>, found the end of the markup"));
}

TEST_CASE(text_between_tags_is_an_error) {
    CHECK_EQ(parseError("<Window>\n  <Label>Hello</Label>\n</Window>"),
             std::string("line 2, column 10: text between tags is not supported (inside <Label>); use an attribute such as text=\"...\""));
}

TEST_CASE(markup_error_has_location_and_message) {
    try {
        MarkupParser::parse("<Window>\n  <Label>");
        CHECK(false);
    } catch (const velo::MarkupError& error) {
        CHECK_EQ(error.line(), 2);
        CHECK_EQ(error.column(), 3);
        CHECK_EQ(error.message(), std::string("<Label> is not closed: the markup ends before </Label>"));
    }
}

TEST_CASE(parse_hex_color) {
    SDL_Color fallback = {1, 2, 3, 4};
    SDL_Color c        = velo::parseHexColor("#18181B", fallback);
    CHECK_EQ(int(c.r), 0x18);
    CHECK_EQ(int(c.g), 0x18);
    CHECK_EQ(int(c.b), 0x1B);
    CHECK_EQ(int(c.a), 255);

    CHECK_EQ(int(velo::parseHexColor("18181B", fallback).a), 4);   // no '#'
    CHECK_EQ(int(velo::parseHexColor("#FFF", fallback).a), 4);     // short form unsupported
    CHECK_EQ(int(velo::parseHexColor("", fallback).a), 4);
    CHECK_EQ(int(velo::parseHexColor("#18181G", fallback).a), 4);  // not a hex digit
    CHECK_EQ(int(velo::parseHexColor("#-1-1-1", fallback).a), 4);
    CHECK_EQ(int(velo::parseHexColor("#abcdef", fallback).b), 0xEF); // lowercase is fine
}

TEST_CASE(parse_int_with_fallback) {
    CHECK_EQ(velo::parseInt("165"), 165);
    CHECK_EQ(velo::parseInt("-3"), -3);
    CHECK_EQ(velo::parseInt("", 24), 24);
    CHECK_EQ(velo::parseInt("abc", 7), 7);
    CHECK_EQ(velo::parseInt("12px", 7), 7); // The whole value must be a number
    CHECK_EQ(velo::parseInt(" 12", 7), 7);
}
