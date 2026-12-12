#ifndef METEORSHIP_GRAPH_CSS_H
#define METEORSHIP_GRAPH_CSS_H

// The stylesheet: a small part of CSS as JavaFX uses it (UI_SCREENS.md, Stylesheet).
//
//   .button.secondary:hover { -fx-background-color: cyan-deep; -fx-text-fill: text; }
//   .hud Label { -fx-font: label; }
//
// Selectors are a node's kind (Button), #id, .class and :hover / :pressed / :disabled /
// :selected / :focused / :showing, joined by spaces for "inside". The more specific rule
// wins, then the later one; a node's style="..." beats them all, and a value set in the
// view file, by a binding or from Lua beats that.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "game/UI/Graph/Node.h"

namespace ms::ui::graph {
    struct Declaration {
        Prop prop;
        Value value;
    };

    struct Selector {
        struct Compound {
            std::string type;                 // a kind's name, or empty for any
            std::string id;
            std::vector<std::string> classes;
            std::uint8_t pseudo = 0;          // PseudoState bits it needs
        };
        std::vector<Compound> parts;          // outermost first
        int specificity = 0;                  // ids, then classes and pseudo-classes, then kinds
    };

    struct Rule {
        std::vector<Selector> selectors;
        std::vector<Declaration> declarations;
    };

    struct Stylesheet {
        std::vector<Rule> rules;
    };

    // `css` read leniently, like a browser: what can't be read is left out, and why goes
    // into `warnings` ("line 4: -fx-colour is not a property")
    [[nodiscard]] Stylesheet parseStylesheet(std::string_view css, std::vector<std::string>& warnings);
    // "a: b; c: d" (a style="" attribute)
    [[nodiscard]] std::vector<Declaration> parseDeclarations(std::string_view text, std::vector<std::string>& warnings);
    // the node's state as the pseudo-classes see it (its own flags, disabled, selected)
    [[nodiscard]] std::uint8_t stateOf(const Node& node);
    [[nodiscard]] bool matches(const Selector& selector, const Node& node);
    // gives every node under `root` whose style is out of date its stylesheet values: the
    // sheets in order (later ones win a tie), then its own style=""
    void applyStyles(Node& root, const std::vector<const Stylesheet*>& sheets);
}

#endif //METEORSHIP_GRAPH_CSS_H
