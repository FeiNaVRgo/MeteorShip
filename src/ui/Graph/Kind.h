#ifndef METEORSHIP_GRAPH_KIND_H
#define METEORSHIP_GRAPH_KIND_H

// The kinds of node a view is made of (UI_SCREENS.md), and what is true of every node of a
// kind whatever it holds: one line each in `Kind`, one row each in `Kinds`. The stylesheet,
// layout, painting, the mouse, view files, Lua and the UI editor all ask here (info(kind)).
//
// A new kind: its line and its row below (at the same place). What it does is then up to
//   Layout.cpp   contentWidth and contentHeight, how big it is; layout, for one that holds nodes
//   Paint.cpp    Painter::content, what it draws
// and for the UI editor, tools/ui_editor/Attributes.cpp: library (where it is offered), kindHelp,
// startingAttributes, and the attributes that are only for it.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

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

    enum class KindGroup : std::uint8_t {
        Pane,      // a box, for other nodes or for itself
        Control,   // shows or takes something
        Structure, // stands for nodes that come from elsewhere
    };

    struct KindInfo {
        Kind kind;                     // the row's own (checked below)
        std::string_view name;         // its element in a view file, and its name in the stylesheet
        std::string_view styleClass;   // the class every node of it has, as JavaFX's controls do; empty: none
        KindGroup group;
        bool holdsChildren = false;    // other nodes may be written inside it
        // As JavaFX's: it fills what its parent gives it. Without, it keeps its preferred size
        // unless given a maxWidth / maxHeight (Infinity).
        bool grows = true;
        bool box = true;               // its background and border are its whole box's; without, it draws them its own way
        bool clips = false;            // nothing in it shows outside it
        bool takesMouse = false;       // always, not only with a background or a handler
        bool showsText = false;        // its own words, in its font
        bool centersText = false;      // in the middle without an alignment, not on the left
    };

    inline constexpr std::array<KindInfo, KindCount> Kinds{{
        {.kind = Kind::Pane, .name = "Pane", .styleClass = "", .group = KindGroup::Pane, .holdsChildren = true},
        {.kind = Kind::StackPane, .name = "StackPane", .styleClass = "", .group = KindGroup::Pane, .holdsChildren = true},
        {.kind = Kind::VBox, .name = "VBox", .styleClass = "", .group = KindGroup::Pane, .holdsChildren = true},
        {.kind = Kind::HBox, .name = "HBox", .styleClass = "", .group = KindGroup::Pane, .holdsChildren = true},
        {.kind = Kind::AnchorPane, .name = "AnchorPane", .styleClass = "", .group = KindGroup::Pane, .holdsChildren = true},
        {.kind = Kind::TilePane, .name = "TilePane", .styleClass = "", .group = KindGroup::Pane, .holdsChildren = true},
        {.kind = Kind::ScrollPane, .name = "ScrollPane", .styleClass = "scroll-pane", .group = KindGroup::Pane,
         .holdsChildren = true, .clips = true, .takesMouse = true},
        {.kind = Kind::Region, .name = "Region", .styleClass = "", .group = KindGroup::Pane},
        {.kind = Kind::Label, .name = "Label", .styleClass = "label", .group = KindGroup::Control, .grows = false, .showsText = true},
        {.kind = Kind::Button, .name = "Button", .styleClass = "button", .group = KindGroup::Control,
         .grows = false, .takesMouse = true, .showsText = true, .centersText = true},
        {.kind = Kind::ToggleButton, .name = "ToggleButton", .styleClass = "toggle-button", .group = KindGroup::Control,
         .grows = false, .takesMouse = true, .showsText = true, .centersText = true},
        {.kind = Kind::CheckBox, .name = "CheckBox", .styleClass = "check-box", .group = KindGroup::Control,
         .grows = false, .box = false, .takesMouse = true, .showsText = true},
        {.kind = Kind::Slider, .name = "Slider", .styleClass = "slider", .group = KindGroup::Control, .box = false, .takesMouse = true},
        {.kind = Kind::ComboBox, .name = "ComboBox", .styleClass = "combo-box", .group = KindGroup::Control, .takesMouse = true, .showsText = true},
        {.kind = Kind::ImageView, .name = "ImageView", .styleClass = "image-view", .group = KindGroup::Control, .grows = false},
        {.kind = Kind::Bar, .name = "Bar", .styleClass = "bar", .group = KindGroup::Control},
        {.kind = Kind::KeyCap, .name = "KeyCap", .styleClass = "key-cap", .group = KindGroup::Control,
         .grows = false, .box = false, .showsText = true, .centersText = true},
        {.kind = Kind::Canvas, .name = "Canvas", .styleClass = "canvas", .group = KindGroup::Control, .clips = true},
        {.kind = Kind::TextField, .name = "TextField", .styleClass = "text-field", .group = KindGroup::Control, .showsText = true},
        {.kind = Kind::Include, .name = "Include", .styleClass = "", .group = KindGroup::Structure},
        {.kind = Kind::Repeat, .name = "Repeat", .styleClass = "", .group = KindGroup::Structure, .holdsChildren = true, .box = false},
    }};
    static_assert([] {
        for (std::size_t i = 0; i < Kinds.size(); ++i) {
            if (static_cast<std::size_t>(Kinds[i].kind) != i || Kinds[i].name.empty()) return false;
        }
        return true;
    }(), "each kind's row must be where the kind is in the enum, with its name");

    [[nodiscard]] constexpr const KindInfo& info(const Kind kind) { return Kinds[static_cast<std::size_t>(kind)]; }

    // a kind by its element name ("VBox"), and back
    [[nodiscard]] constexpr std::optional<Kind> kindByName(const std::string_view name) {
        for (const auto& row : Kinds) {
            if (row.name == name) return row.kind;
        }
        return std::nullopt;
    }
    [[nodiscard]] constexpr std::string_view kindName(const Kind kind) { return info(kind).name; }
}

#endif //METEORSHIP_GRAPH_KIND_H
