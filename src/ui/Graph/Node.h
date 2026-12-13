#ifndef METEORSHIP_GRAPH_NODE_H
#define METEORSHIP_GRAPH_NODE_H

// The UI's scene graph, in the manner of JavaFX (UI_SCREENS.md): a tree of nodes made once
// from a view file (assets/screens/<name>.xml), styled by a stylesheet, laid out by its
// panes, drawn every frame, and driven by a Lua controller.
//
// Every kind of node is this one struct with a Kind: the panes (Pane, StackPane, VBox,
// HBox, AnchorPane, TilePane, ScrollPane, Region) and the controls (Label, Button,
// ToggleButton, CheckBox, Slider, ComboBox, ImageView, Bar, KeyCap, Canvas), plus Repeat,
// which stands for its children once per item of a list. One property table (Props)
// serves the view files, the stylesheet, bindings and Lua alike.

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "ui/Nuklear/nuklear_config.h"

namespace ms::ui::graph {
    enum class Kind : std::uint8_t {
        Pane,        // children where their layoutX/layoutY say
        StackPane,   // children on top of each other, placed by alignment
        VBox,        // children down, one under the other
        HBox,        // children across
        AnchorPane,  // children held at distances from its edges
        TilePane,    // children in rows of equal tiles, wrapping
        ScrollPane,  // one child, scrolled up and down by the wheel
        Region,      // an empty box: a background, a rule, a gap
        Label,
        Button,
        ToggleButton,
        CheckBox,
        Slider,
        ComboBox,
        ImageView,   // a sprite the game handed the model (by number) or named
        Bar,         // a fraction: ticks, cells or a fill
        KeyCap,      // a key's name in a small box
        Canvas,      // drawn by its controller every frame (onDraw)
        TextField,   // one line of text the player types
        Include,     // another view file's nodes here (source="item_card"), sharing this view's controller
        Repeat,      // its children once per item of a list (items="${list}")
    };
    inline constexpr std::size_t KindCount = static_cast<std::size_t>(Kind::Repeat) + 1;

    struct Insets {
        float top = 0.f, right = 0.f, bottom = 0.f, left = 0.f;
        [[nodiscard]] float width() const { return left + right; }
        [[nodiscard]] float height() const { return top + bottom; }
        bool operator==(const Insets&) const = default;
    };

    // a point of a box as fractions (JavaFX's Pos: TOP_LEFT is (0, 0), CENTER (0.5, 0.5));
    // BASELINE_LEFT and the like have y = -1: an HBox lines its texts up on one baseline
    struct Pos {
        float x = 0.f, y = 0.f;
        bool operator==(const Pos&) const = default;
    };

    enum class Look : int { None, Glass, Solid, Dashed };      // -ms-look: a background in the pixel-holo style
    enum class FontId : int { Body, Small, Label, LabelBold, Number, NumberLarge, Title, Mono };
    inline constexpr std::size_t FontCount = static_cast<std::size_t>(FontId::Mono) + 1;
    // blocks: flat cells with a 2 px gap; blocks-left fills them from the right end
    enum class BarStyle : int { Ticks, Cells, Fill, Blocks, BlocksLeft };

    inline constexpr float Infinite = std::numeric_limits<float>::infinity();

    // the properties a node can be given; each has a name in a view file (camelCase), in
    // the stylesheet (kebab-case, -fx- or -ms-) and in Lua (snake_case), see Node.cpp
    enum class Prop : std::uint8_t {
        Visible, Managed, Disable, MouseTransparent, Opacity,
        LayoutX, LayoutY, TranslateX, TranslateY,
        PrefWidth, PrefHeight, MinWidth, MinHeight, MaxWidth, MaxHeight,
        Padding, Spacing, Hgap, Vgap, Alignment, FillWidth, FillHeight, PrefTileWidth, PrefTileHeight, Clip,
        // constraints a parent reads off its child
        Margin, StackAlignment, Hgrow, Vgrow, TopAnchor, LeftAnchor, RightAnchor, BottomAnchor,
        // look
        Background, Look, BorderColor, BorderWidth, CornerStep, Font, TextFill, Halo, WrapText,
        EdgeColor, PressOffset, OffColor, Tint, MarkColor, MarkSize, BarStyle, Cells, ImageScale, ImageBottom,
        Min, Max, Step, MaxLength, PrefColumns,
        Count_
    };
    inline constexpr std::size_t PropCount = static_cast<std::size_t>(Prop::Count_);

    using Value = std::variant<std::monostate, float, bool, nk_color, Insets, Pos, int>;

    enum class ValueType : std::uint8_t { Number, Boolean, Color, Insets, Pos, Look, Font, BarStyle };

    struct PropInfo {
        Prop prop;
        std::string_view xml;  // in a view file: prefWidth, VBox.vgrow
        std::string_view css;  // in the stylesheet: -fx-pref-width; empty: not styleable
        std::string_view lua;  // on a node in Lua: pref_width
        ValueType type;
    };
    [[nodiscard]] const PropInfo& info(Prop prop);
    [[nodiscard]] const PropInfo* propByXml(std::string_view name);
    [[nodiscard]] const PropInfo* propByCss(std::string_view name);
    [[nodiscard]] const PropInfo* propByLua(std::string_view name);
    // a value written as text (an attribute, a stylesheet value, a binding's text); nullopt
    // when it isn't one of its type
    [[nodiscard]] std::optional<Value> parseValue(ValueType type, std::string_view text);
    // a colour by its palette name ("cyan-mid") or #rrggbb / #rrggbbaa, or "transparent"
    [[nodiscard]] std::optional<nk_color> parseColor(std::string_view text);
    // the names a value of this type can be written as, as a view file writes them (the
    // palette's colours, TOP_LEFT..., the fonts, true/false); none for numbers and insets
    [[nodiscard]] std::vector<std::string> valueNames(ValueType type);

    // what a node does when used (onAction="#handler"): the controller's function names
    enum class Event : std::uint8_t {
        Action, MouseEntered, MouseExited, MousePressed, MouseReleased, MouseClicked, Scroll,
        DragDetected, DragOver, DragDropped, DragDone, Draw, MouseMoved, DragEntered, DragExited,
        Count_
    };
    inline constexpr std::size_t EventCount = static_cast<std::size_t>(Event::Count_);
    [[nodiscard]] std::string_view eventXmlName(Event event); // "onAction"
    [[nodiscard]] std::optional<Event> eventByXml(std::string_view name);

    // the states the stylesheet's pseudo-classes test (:hover, :pressed, :disabled, :selected, :focused)
    enum PseudoState : std::uint8_t {
        Hover = 1u << 0u,
        Pressed = 1u << 1u,
        Disabled = 1u << 2u,
        Selected = 1u << 3u,
        Focused = 1u << 4u,
        Showing = 1u << 5u, // a ComboBox's list is open
    };

    // What a value comes from: ${path} in a view file. "${!busy}" is true while busy isn't;
    // "VOLUME ${volume}%" fills the text in.
    struct Path {
        std::vector<std::string> keys;
        bool negated = false;
        [[nodiscard]] std::string text() const;
    };
    struct Template {
        struct Part {
            std::string literal;
            std::optional<Path> path;
        };
        std::vector<Part> parts;
        [[nodiscard]] const Path* single() const; // the whole text is one ${binding}
    };

    // what a binding sets: a property, or one of a node's own fields
    enum class Field : std::uint8_t { Text, Value, Selected, Items, Image, Tooltip, StyleClass };
    struct Binding {
        std::variant<Prop, Field> target;
        Template source;
        // the text it last read and what that made, so the same text isn't read again every frame
        std::string lastText;
        Value lastValue;
    };

    struct Node {
        Kind kind = Kind::Pane;
        std::string id;                   // fx:id: the controller finds it as self.<id>
        std::vector<std::string> classes; // styleClass, after the kind's own ("button")
        int line = 0;                     // in its view file
        // the line in the shown view's own file it stands for: its own, or for what an <Include>
        // brought in, that <Include>'s (the UI editor finds a node's element by it)
        int viewLine = 0;
        Node* parent = nullptr;
        std::vector<std::unique_ptr<Node>> children;

        // ---- properties: set (view file, Lua, bindings), else the stylesheet's, else none ----
        std::array<Value, PropCount> set{};
        std::array<Value, PropCount> styled{};
        std::string inlineStyle; // style="-fx-text-fill: cyan"

        // ---- a node's own fields ----
        std::string text;                     // Label, Button, ToggleButton, KeyCap, CheckBox's words
        double value = 0.0;                   // Slider, Bar; a ComboBox's picked option (from 1)
        bool selected = false;                // CheckBox, ToggleButton
        std::vector<std::string> items;       // ComboBox's options
        std::variant<int, std::string> image; // ImageView: a number from the model, or a sprite's name
        std::string tooltip;                  // shown by the mouse after it rests on the node a moment
        std::string includeSource;            // Include: the view file it stands for
        std::array<std::string, EventCount> handlers{};
        std::vector<Binding> bindings;
        std::optional<Path> repeatItems;      // Repeat: items="${list}"
        std::vector<std::unique_ptr<Node>> repeatTemplate; // Repeat: one item's nodes, copied per item
        int repeatIndex = 0;                  // in a Repeat's copy: its item's number (from 1)

        // ---- state ----
        // made the first time something outside the tree (Lua, the input) holds on to it;
        // gone with the node, so those hold a weak_ptr and know when it is
        std::shared_ptr<bool> life;
        std::uint8_t pseudo = 0;      // PseudoState bits
        bool styleDirty = true;       // the stylesheet must be matched again
        float scroll = 0.f;           // ScrollPane: how far down
        // where it was laid out (window pixels, translation included) and its preferred size
        float x = 0.f, y = 0.f, width = 0.f, height = 0.f;
        // what layout worked out, kept for the rest of the pass (Layout.cpp): a pane asks its
        // children's sizes many times while it lays them out
        mutable std::uint32_t pass = 0;
        mutable float passPrefWidth = -1.f;
        mutable float passHeightFor = -1.f; // the width passPrefHeight was worked out for
        mutable float passPrefHeight = -1.f;
        // its text's width in its font, kept until either changes
        mutable std::string measuredText;
        mutable int measuredFont = -1;
        mutable float measuredWidth = 0.f;

        // the value in force: what was set, else what the stylesheet says, else `fallback`
        [[nodiscard]] const Value& valueOf(Prop prop) const;
        [[nodiscard]] float number(Prop prop, float fallback = 0.f) const;
        [[nodiscard]] std::optional<float> optionalNumber(Prop prop) const;
        [[nodiscard]] bool flag(Prop prop, bool fallback = false) const;
        [[nodiscard]] nk_color color(Prop prop, nk_color fallback = {0, 0, 0, 0}) const;
        [[nodiscard]] Insets insets(Prop prop) const;
        [[nodiscard]] Pos pos(Prop prop, Pos fallback = {}) const;
        [[nodiscard]] int choice(Prop prop, int fallback = 0) const;
        void setValue(Prop prop, Value value);

        [[nodiscard]] bool shown() const { return flag(Prop::Visible, true); }
        [[nodiscard]] bool managed() const { return flag(Prop::Managed, true) && shown(); }
        [[nodiscard]] bool disabled() const; // its own Disable or a parent's
        [[nodiscard]] bool hasClass(std::string_view name) const;
        void addClass(std::string_view name);
        void removeClass(std::string_view name);
        // marks it and everything under it to be styled again
        void restyle();
        // the first node with this fx:id under it (itself included)
        [[nodiscard]] Node* find(std::string_view id);
        [[nodiscard]] std::weak_ptr<bool> token();
    };

    // a node held from outside its tree: nullptr once the node is gone
    struct NodeRef {
        std::weak_ptr<bool> alive;
        Node* node = nullptr;

        NodeRef() = default;
        explicit NodeRef(Node& target) : alive(target.token()), node(&target) {}
        [[nodiscard]] Node* get() const { return node && !alive.expired() ? node : nullptr; }
        bool operator==(const NodeRef& other) const { return get() == other.get(); }
    };

    // a node's kind by its element name ("VBox"), and back
    [[nodiscard]] std::optional<Kind> kindByName(std::string_view name);
    [[nodiscard]] std::string_view kindName(Kind kind);
    // the style class every node of a kind has ("button" for Button), as JavaFX's controls do
    [[nodiscard]] std::string_view kindClass(Kind kind);
    // a deep copy (parents set; state reset)
    [[nodiscard]] std::unique_ptr<Node> clone(const Node& node);
}

#endif //METEORSHIP_GRAPH_NODE_H
