#ifndef METEORSHIP_UILAYOUT_H
#define METEORSHIP_UILAYOUT_H

// A screen's layout as read from its XML file, assets/screens/<name>.xml (UI_SCREENS.md): what
// sits where, in which look, which of the screen's Lua data each part shows ({bindings})
// and which action each control sends. Plain data, no Nuklear and no Lua: Ui draws it
// (UiScreens.cpp) with the table the screen's script (scripts/lua/ui/<name>.lua) makes.

#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/nuklear_config.h"

namespace ms::ui::layout {
    // Where a value is in the screen's data: "left.label" is the key "label" of the table
    // under "left". The first key is looked for in the rows of the lists being drawn,
    // innermost first, then in the data itself. "!left" is true when "left" is not.
    struct Path {
        std::vector<std::string> keys;
        bool negated = false;

        [[nodiscard]] std::string text() const; // as written, "!left.label"
    };

    // A text with {bindings} in it, "VOLUME {volume}%". Read once when the file loads.
    struct Template {
        struct Part {
            std::string literal;       // the text before the binding (or all of it)
            std::optional<Path> path;  // the binding after it, if any
        };
        std::vector<Part> parts;

        // the whole text is one binding ("{volume}"): its value is used as it is
        [[nodiscard]] const Path* single() const;
        // no bindings in it: the text is always the same
        [[nodiscard]] bool constant() const;
        // the text of a template with no bindings
        [[nodiscard]] std::string literal() const;
    };

    // a number written in the file, or one taken from the data ("{left.max}")
    struct Number {
        float value = 0.f;
        std::optional<Path> path;
    };

    enum class Kind {
        Layer,    // the whole window, no input: free text over everything (or under it)
        Panel,    // a box of rows in the look (a Nuklear window)
        Row,      // one row of cells across a panel
        List,     // its rows again for every item of a Lua list
        Rule,     // a thin line across
        Spacer,   // empty height
        Text,     // a line of text (title is a text with other defaults)
        Button,
        Slider,
        Checkbox,
        Combo,    // a drop-down list
        Skip,     // empty cells in a row
    };

    enum class Font { Body, Small, Label, LabelBold, Number, NumberLarge, Title, Mono };
    enum class ButtonStyle { Primary, Secondary, Danger, Tab, TabActive };
    enum class Look { Glass, Solid, None };
    enum class Align { Left, Center, Right };

    // a point of a box, as fractions of its width and height: (0, 0) its top-left corner,
    // (0.5, 0.5) its middle
    struct Anchor {
        float x = 0.f;
        float y = 0.f;
    };

    // one element of the file and everything under it; what each kind reads is in
    // UI_SCREENS.md, the rest keeps its default
    struct Node {
        Kind kind = Kind::Text;
        std::string element; // the element's name as written ("title" for a Text)
        int line = 0;        // in the file, for messages
        // if="path": left out (it takes no cell either) while the value is false or nil
        std::optional<Path> condition;

        // placement: panels in the window, a layer's texts
        Anchor anchor;      // the window's point it hangs from
        Anchor pivot;       // its own point that sits there (a panel's; defaults to anchor)
        float x = 0.f;      // moved from there by this much
        float y = 0.f;      // (a layer text's y is its baseline)
        float width = 0.f;  // a panel's
        // a panel's, a row's or a cell's own row; none = a panel fits its rows, a cell
        // gets its kind's usual height
        std::optional<float> height;

        // look
        Look look = Look::Glass;  // a panel's
        bool background = false;  // a layer behind every other window
        Font font = Font::Body;
        nk_color color{230, 246, 250, 255};
        bool halo = false;
        Align align = Align::Left;
        ButtonStyle style = ButtonStyle::Primary;

        Template text;   // a text's or button's words
        std::string action;            // what a control sends when used
        std::optional<Template> arg;   // sent along with it
        std::optional<Path> value;     // a control's value (number, boolean, list index)
        std::optional<Path> options;   // a combo's choices: a Lua list of strings
        std::optional<Path> enabled;   // a button's: greyed out while false
        Number min{0.f}, max{1.f}, step{0.05f}; // a slider's
        float popupWidth = 400.f;      // a combo's list when open
        float popupHeight = 220.f;
        float itemHeight = 26.f;
        std::optional<Path> bind;      // a list's items
        std::vector<float> columns;    // a row's cell widths; 0 = a share of what is left
        int count = 1;                 // a skip's cells

        std::vector<Node> children;
    };

    struct Screen {
        std::string name;
        std::vector<Node> nodes;           // its layers and panels, back to front
        std::vector<std::string> warnings; // what was ignored ("line 4: <text> has no 'colour'")
    };

    // The screen in `xml`. A file that can't be drawn (not XML, an unknown element or
    // value) gives the first problem, "line 12: <buton> is not an element of a panel";
    // what can be ignored (an unknown attribute) lands in warnings.
    [[nodiscard]] std::expected<Screen, std::string> parse(std::string_view xml, std::string_view name);

    // the height a cell of this kind gets when it has a row of its own and no h
    [[nodiscard]] float usualHeight(const Node& node);
    // every node, depth first, with the list nodes it is inside (outermost first)
    void forEach(const Screen& screen, const std::function<void(const Node&, const std::vector<const Node*>& lists)>& visit);
    // the actions its controls send, each once, in the order they appear
    [[nodiscard]] std::vector<std::string> actions(const Screen& screen);
}

#endif //METEORSHIP_UILAYOUT_H
