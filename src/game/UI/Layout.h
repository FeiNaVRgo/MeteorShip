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

    // a number written in the file, or one taken from the data ("{left.max}"); `value`
    // stands in while the data has no number there
    struct Number {
        float value = 0.f;
        std::optional<Path> path;
    };

    // a colour written in the file, or a colour's name (or #rrggbb) taken from the data
    struct Color {
        nk_color value{230, 246, 250, 255};
        std::optional<Path> path;
    };

    // true or false written in the file, or taken from the data
    struct Flag {
        bool value = false;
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
        // placed on a layer (or in a box, a stack or a list there):
        Box,      // a rectangle the elements in it are placed in, filled or not
        Rect,     // a filled rectangle
        Frame,    // a box in the look: stepped corners, a border and a fill
        Dashed,   // a dashed outline (an empty slot)
        Sprite,   // a picture the game handed the data, as big as fits its box
        Bar,      // a fraction of something: ticks, cells or a plain fill
        Keycap,   // a key's name in a small filled box ("SHIFT")
        Stack,    // its elements one after another, across (row) or down (column)
    };

    enum class Font { Body, Small, Label, LabelBold, Number, NumberLarge, Title, Mono };
    enum class ButtonStyle { Primary, Secondary, Danger, Tab, TabActive };
    enum class Look { Glass, Solid, None };
    enum class Align { Left, Center, Right };
    enum class BarStyle { Ticks, Cells, Fill };
    enum class Direction { Row, Column };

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
        // in a layer: placed by anchor and x/y, not laid out in a panel's rows
        bool placed = false;
        // if="path": left out (it takes no cell either) while the value is false or nil
        std::optional<Path> condition;

        // placement: a panel in the window; a placed element in the box it is in
        Anchor anchor;       // the point of the window (or box) it hangs from
        Anchor pivot;        // its own point that sits there (defaults to anchor)
        Number x, y;         // moved from there by this much (a point text's y is its baseline)
        // A panel's width, and a placed element's size. A placed text with a width is laid
        // out in that box like a panel's text; without one it is placed at a point.
        std::optional<Number> width;
        // a panel's (none = it fits its rows), a row's or a cell's own row (none = its
        // kind's usual height), a placed element's
        std::optional<Number> height;

        // look
        Look look = Look::Glass;  // a panel's
        bool background = false;  // a layer behind every other window
        Font font = Font::Body;
        Color color;              // text; a rect's, a bar's lit part, a frame's border, a sprite's tint
        Color fill{{0, 0, 0, 0}};  // a box's, a frame's inside, a keycap's
        Color off{{0, 0, 0, 0}};   // a bar's unlit part
        std::optional<Color> back;// a strip behind a text
        Flag halo;
        Align align = Align::Left;
        ButtonStyle style = ButtonStyle::Primary;
        BarStyle bar = BarStyle::Ticks;
        float corner = 2.f;       // a frame's corner steps
        float thickness = 2.f;    // a frame's border, a dashed outline's line
        std::optional<Path> image;// a sprite's: the number the game gave the picture

        // stacks and lists on a layer
        Direction direction = Direction::Row;
        float spacing = 0.f;      // a stack's room between its elements
        std::optional<float> gap; // an element's room after it in a stack (else the stack's spacing)
        float dx = 0.f;           // a list's: how far each item is from the one before
        float dy = 0.f;

        Template text;   // a text's, button's or keycap's words
        std::string action;            // what a control sends when used
        std::optional<Template> arg;   // sent along with it
        std::optional<Path> value;     // a control's value (number, boolean, list index); a bar's fraction
        std::optional<Path> options;   // a combo's choices: a Lua list of strings
        std::optional<Path> enabled;   // a button's: greyed out while false
        Number min{0.f}, max{1.f}, step{0.05f}; // a slider's
        float popupWidth = 400.f;      // a combo's list when open
        float popupHeight = 220.f;
        float itemHeight = 26.f;
        std::optional<Path> bind;      // a list's items
        std::vector<float> columns;    // a row's cell widths; 0 = a share of what is left
        int count = 1;                 // a skip's cells, a cells bar's cells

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

    // a colour by its name in the palette ("cyan-mid") or as #rrggbb / #rrggbbaa
    [[nodiscard]] std::optional<nk_color> colorNamed(std::string_view name);
    // the height a cell of this kind gets when it has a row of its own and no h
    [[nodiscard]] float usualHeight(const Node& node);
    // every node, depth first, with the list nodes it is inside (outermost first)
    void forEach(const Screen& screen, const std::function<void(const Node&, const std::vector<const Node*>& lists)>& visit);
    // the actions its controls send, each once, in the order they appear
    [[nodiscard]] std::vector<std::string> actions(const Screen& screen);
}

#endif //METEORSHIP_UILAYOUT_H
