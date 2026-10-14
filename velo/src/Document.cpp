#include "velo/Document.h"

#include "velo/Widgets.h"

namespace velo {

UIDocument UIFactory::loadFromMarkup(std::string_view markup, const Theme& theme) {
    UIDocument doc;
    MarkupNode rootNode = MarkupParser::parse(markup);

    if (rootNode.tag == "Window") {
        doc.title   = rootNode.attr("title", doc.title);
        doc.width   = parseInt(rootNode.attr("width"), doc.width);
        doc.height  = parseInt(rootNode.attr("height"), doc.height);
        doc.bgColor = parseHexColor(rootNode.attr("bg"), theme.windowBg);
        doc.customChrome = rootNode.attr("chrome", "custom") != "system";
        doc.iconPath     = rootNode.attr("icon");

        if (!rootNode.children.empty()) {
            doc.root = buildWidget(rootNode.children.front(), doc, theme);
        }
    }
    return doc;
}

std::unique_ptr<Widget> UIFactory::buildWidget(const MarkupNode& node, UIDocument& doc, const Theme& theme) {
    std::unique_ptr<Widget> widget;

    if (node.tag == "StackPanel") {
        auto panel     = std::make_unique<StackPanel>();
        panel->padding = parseInt(node.attr("padding"), 24);
        panel->spacing = parseInt(node.attr("spacing"), 14);
        widget         = std::move(panel);
    } else if (node.tag == "Label") {
        SDL_Color col = parseHexColor(node.attr("color"), theme.textPrimary);
        widget        = std::make_unique<Label>(node.attr("text"), col);
    } else if (node.tag == "Button") {
        int w  = parseInt(node.attr("width"), 150);
        int h  = parseInt(node.attr("height"), 38);
        widget = std::make_unique<Button>(node.attr("text"), w, h);
    } else {
        widget = std::make_unique<Widget>();
    }

    widget->id = node.attr("id");
    if (!widget->id.empty()) {
        doc.idRegistry[widget->id] = widget.get();
    }

    for (const auto& childNode : node.children) {
        widget->addChild(buildWidget(childNode, doc, theme));
    }
    return widget;
}

} // namespace velo
