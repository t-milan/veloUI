#include <velo/Markup.h>
#include <velo/Theme.h>

#include <check.h>

#include <string>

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

TEST_CASE(empty_or_non_markup_input_yields_empty_node) {
    CHECK_EQ(MarkupParser::parse("").tag, std::string());
    CHECK_EQ(MarkupParser::parse("   just text").tag, std::string());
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
}

TEST_CASE(parse_int_with_fallback) {
    CHECK_EQ(velo::parseInt("165"), 165);
    CHECK_EQ(velo::parseInt("", 24), 24);
    CHECK_EQ(velo::parseInt("abc", 7), 7);
}
