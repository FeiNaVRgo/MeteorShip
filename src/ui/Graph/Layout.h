#ifndef METEORSHIP_GRAPH_LAYOUT_H
#define METEORSHIP_GRAPH_LAYOUT_H

// The panes' layout, after JavaFX's: every node has a preferred size (its content and
// padding, or prefWidth/prefHeight), kept between minWidth and maxWidth, and its parent
// pane decides where it goes and how big it is (UI_SCREENS.md, Panes).

#include <functional>

#include "ui/Graph/Node.h"
#include "ui/Graph/Toolkit.h"

namespace ms::ui::graph {
    // sizes that layout leaves room for and painting fills (Paint.cpp)
    inline constexpr float CheckSide = 16.f;  // a CheckBox's box, without a markSize
    inline constexpr float CheckGap = 8.f;    // between it and the words
    inline constexpr float ComboArrow = 22.f; // a ComboBox's arrow on the right

    // the font the node's words are in
    [[nodiscard]] const draw::Font& fontOf(const Node& node, const Toolkit& toolkit);

    // its children as its pane lays them out: a Repeat's copies stand in for the Repeat
    void eachChild(Node& node, const std::function<void(Node&)>& each);
    void eachChild(const Node& node, const std::function<void(const Node&)>& each);

    [[nodiscard]] float prefWidth(const Node& node, const Toolkit& toolkit);
    // given its width (a wrapped text's height depends on it)
    [[nodiscard]] float prefHeight(const Node& node, float width, const Toolkit& toolkit);
    // puts the node at (x, y) in window pixels, `width` x `height`, and lays out what is in it
    void layout(Node& node, float x, float y, float width, float height, const Toolkit& toolkit);
    // the same for a whole view: a new layout pass (what it works out is kept for the pass)
    void layoutView(Node& root, float width, float height, const Toolkit& toolkit);
    // the width of the node's text (one line) in its font, measured again only when they change
    [[nodiscard]] float textWidth(const Node& node, const Toolkit& toolkit);

    // a text's lines in `font` no wider than `width` (or one line when it doesn't wrap)
    [[nodiscard]] std::vector<std::string> linesOf(const Node& node, float width, const Toolkit& toolkit);
    [[nodiscard]] float lineHeight(const draw::Font& font);
}

#endif //METEORSHIP_GRAPH_LAYOUT_H
