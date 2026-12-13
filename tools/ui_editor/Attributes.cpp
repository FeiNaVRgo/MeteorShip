#include "ui_editor/Attributes.h"

#include <cmath>
#include <format>
#include <sstream>

namespace ms::ui_editor {
    namespace {
        using ui::graph::Kind;
        using ui::graph::ValueType;

        Input inputOf(const ValueType type) {
            switch (type) {
                case ValueType::Number: return Input::Number;
                case ValueType::Boolean: return Input::Boolean;
                case ValueType::Color: return Input::Color;
                case ValueType::Insets: return Input::Insets;
                case ValueType::Pos: return Input::Pos;
                case ValueType::Look: return Input::Look;
                case ValueType::Font: return Input::Font;
                case ValueType::BarStyle: return Input::BarStyle;
            }
            return Input::Text;
        }

        struct Entry {
            AttributeInfo info;
            // where it matters, as words: "*" (every node), "boxes" (what draws a background),
            // "texts" (what shows words), a kind's name, "in:VBox" (a child of a VBox), "root";
            // none: only once it is set (or every property is asked for)
            std::vector<std::string> where;
        };

        std::vector<std::string> words(const std::string_view text) {
            std::vector<std::string> result;
            std::istringstream in{std::string(text)};
            for (std::string word; in >> word;) result.push_back(word);
            return result;
        }

        Entry make(std::string name, const Group group, const Input input, const std::string_view where, std::string help) {
            Entry entry{.info = {.name = std::move(name), .group = group, .input = input, .prop = std::nullopt, .help = std::move(help)},
                        .where = words(where)};
            if (const auto* property = ui::graph::propByXml(entry.info.name)) {
                entry.info.prop = property->prop;
                if (input == Input::Text) entry.info.input = inputOf(property->type);
            }
            return entry;
        }

        const std::vector<Entry>& entries() {
            static const std::vector<Entry> list = [] {
                using enum Group;
                std::vector<Entry> all;
                const auto add = [&](std::string name, const Group group, const Input input, const std::string_view where, std::string help) {
                    all.push_back(make(std::move(name), group, input, where, std::move(help)));
                };
                // what it is, for the controller and the stylesheet
                add("fx:id", Identity, Input::Name, "*", "The controller finds it as self.<id>.");
                add("fx:controller", Identity, Input::Name, "root", "The controller's name (scripts/lua/ui/<name>.lua); without it, the view's own name.");
                add("styleClass", Identity, Input::Text, "*", "Style classes, space apart; ${state} follows the model.");
                add("style", Identity, Input::Text, "", "The stylesheet's properties for it alone: -fx-text-fill: cyan; ...");

                // what it shows
                add("text", Content, Input::Text, "Label Button ToggleButton CheckBox KeyCap TextField", "Its words; ${name} fills one in.");
                add("value", Content, Input::Number, "Slider Bar ComboBox", "A slider's value, a bar's fraction (0 to 1), a combo box's item (from 1).");
                add("selected", Content, Input::Boolean, "ToggleButton CheckBox", "Ticked / pressed in.");
                add("items", Content, Input::Text, "ComboBox Repeat", "A combo box's items (\"A, B\" or ${list}); a Repeat's list, ${list}.");
                add("image", Content, Input::Sprite, "ImageView", "A sprite's name, or ${picture}: a picture's number the game put in the model.");
                add("source", Content, Input::ViewName, "Include", "The view file brought in here.");
                add("min", Content, Input::Number, "Slider", "The slider's least value.");
                add("max", Content, Input::Number, "Slider", "The slider's greatest value.");
                add("blockIncrement", Content, Input::Number, "Slider", "What the slider snaps to.");
                add("maxLength", Content, Input::Number, "TextField", "The most letters it takes.");
                add("tooltip", Content, Input::Text, "*", "Shown by the mouse once it rests on the node a moment.");

                // where it goes and how big it is
                add("prefWidth", Layout, Input::Text, "*", "Its preferred width in pixels (else its content's).");
                add("prefHeight", Layout, Input::Text, "*", "Its preferred height in pixels (else its content's).");
                add("minWidth", Layout, Input::Text, "", "It is never narrower.");
                add("minHeight", Layout, Input::Text, "", "It is never shorter.");
                add("maxWidth", Layout, Input::Text, "*", "Infinity lets its pane stretch it; USE_PREF_SIZE keeps it at its preferred width.");
                add("maxHeight", Layout, Input::Text, "*", "Infinity lets its pane stretch it; USE_PREF_SIZE keeps it at its preferred height.");
                add("padding", Layout, Input::Text, "boxes Label Button ToggleButton", "Room inside its edge: 16, 6 8, or top right bottom left.");
                add("spacing", Layout, Input::Text, "VBox HBox", "Room between its children.");
                add("alignment", Layout, Input::Text, "StackPane VBox HBox TilePane Label Button ToggleButton",
                    "Where its children (or its words) go: TOP_LEFT, CENTER, BASELINE_LEFT...");
                add("fillWidth", Layout, Input::Text, "VBox TilePane", "VBox: children stretched across (the default). TilePane: tiles stretched to fill a row.");
                add("fillHeight", Layout, Input::Text, "HBox", "Children stretched to its height (the default).");
                add("hgap", Layout, Input::Text, "TilePane", "Room between tiles across.");
                add("vgap", Layout, Input::Text, "TilePane", "Room between rows of tiles.");
                add("prefTileWidth", Layout, Input::Text, "TilePane", "Each tile's width (else the widest child's).");
                add("prefTileHeight", Layout, Input::Text, "TilePane", "Each tile's height (else the tallest child's).");
                add("prefColumns", Layout, Input::Text, "TilePane", "How many tiles it asks room for in a row.");
                add("layoutX", Layout, Input::Text, "in:Pane", "Where it goes in its Pane.");
                add("layoutY", Layout, Input::Text, "in:Pane", "Where it goes in its Pane.");
                add("VBox.vgrow", Layout, Input::Text, "in:VBox", "ALWAYS: it takes the height left over.");
                add("HBox.hgrow", Layout, Input::Text, "in:HBox", "ALWAYS: it takes the width left over.");
                add("VBox.margin", Layout, Input::Insets, "in:VBox", "Room around it in its VBox.");
                add("HBox.margin", Layout, Input::Insets, "in:HBox", "Room around it in its HBox.");
                add("StackPane.alignment", Layout, Input::Text, "in:StackPane", "Where it goes in its StackPane.");
                add("StackPane.margin", Layout, Input::Insets, "in:StackPane", "Room around it in its StackPane.");
                add("TilePane.margin", Layout, Input::Insets, "", "Room around it in its tile.");
                add("margin", Layout, Input::Text, "", "Room around it (the same as VBox.margin and the like).");
                add("AnchorPane.topAnchor", Layout, Input::Text, "in:AnchorPane", "Its distance from the AnchorPane's top.");
                add("AnchorPane.leftAnchor", Layout, Input::Text, "in:AnchorPane", "Its distance from the AnchorPane's left.");
                add("AnchorPane.rightAnchor", Layout, Input::Text, "in:AnchorPane", "Its distance from the AnchorPane's right.");
                add("AnchorPane.bottomAnchor", Layout, Input::Text, "in:AnchorPane", "Its distance from the AnchorPane's bottom.");
                add("translateX", Layout, Input::Text, "", "Moves it after layout, with what is in it.");
                add("translateY", Layout, Input::Text, "", "Moves it after layout, with what is in it.");
                add("clip", Layout, Input::Text, "", "What is in it is cut at its edges.");

                // how it looks
                add("background", Look, Input::Text, "boxes Button ToggleButton KeyCap", "A colour.");
                add("look", Look, Input::Text, "boxes", "glass (dithered, framed: the panels), solid, dashed (an empty slot) or none.");
                add("borderColor", Look, Input::Text, "boxes", "Its frame's colour.");
                add("borderWidth", Look, Input::Text, "boxes", "Its frame's thickness.");
                add("cornerStep", Look, Input::Text, "boxes", "Top-left and bottom-right corners cut in two steps this big.");
                add("font", Look, Input::Text, "texts", "body, small, label, label-bold, number, number-large, title, mono.");
                add("textFill", Look, Input::Text, "texts", "Its words' colour.");
                add("halo", Look, Input::Text, "Label", "true: its words glow.");
                add("wrapText", Look, Input::Text, "Label", "true: its words break into lines.");
                add("edgeColor", Look, Input::Text, "Button ToggleButton", "A button's lit bottom edge.");
                add("pressOffset", Look, Input::Text, "Button ToggleButton", "How far its words sink while it is pressed.");
                add("markColor", Look, Input::Text, "CheckBox Slider ComboBox Bar", "A tick, a slider's handle and fill, a combo box's arrow, a bar's lit part.");
                add("offColor", Look, Input::Text, "Slider Bar", "A bar's unlit part.");
                add("markSize", Look, Input::Text, "CheckBox Slider", "The tick's or handle's size.");
                add("barStyle", Look, Input::Text, "Bar", "ticks, cells, fill, blocks or blocks-left.");
                add("cells", Look, Input::Text, "Bar", "How many cells (barStyle cells).");
                add("tint", Look, Input::Text, "ImageView", "The picture's colour.");
                add("imageScale", Look, Input::Text, "ImageView", "The largest whole-number scale it is drawn at.");
                add("imageBottom", Look, Input::Text, "ImageView", "true: it stands on its box's bottom.");
                add("opacity", Look, Input::Text, "", "0 to 1, with everything in it.");

                // what it does
                add("visible", Behaviour, Input::Text, "*", "false (or ${!flag}) hides it; hidden, it takes no room.");
                add("managed", Behaviour, Input::Text, "", "false: it takes no room.");
                add("disable", Behaviour, Input::Text, "Button ToggleButton CheckBox Slider ComboBox TextField", "Greyed out, with everything in it.");
                add("mouseTransparent", Behaviour, Input::Text, "", "It lets the mouse through to the game.");

                // the controller's functions it calls
                for (std::size_t i = 0; i < ui::graph::EventCount; ++i) {
                    const auto event = static_cast<ui::graph::Event>(i);
                    std::string where;
                    std::string help;
                    switch (event) {
                        case ui::graph::Event::Action:
                            where = "Button ToggleButton CheckBox Slider ComboBox TextField";
                            help = "Clicked, ticked, moved, picked, or Enter typed.";
                            break;
                        case ui::graph::Event::Draw:
                            where = "Canvas";
                            help = "Draws it every frame: function(self, g, width, height).";
                            break;
                        case ui::graph::Event::DragDetected: help = "Pressed and moved: returns what is dragged."; break;
                        case ui::graph::Event::DragOver: help = "A drag over it: true if it would take it."; break;
                        case ui::graph::Event::DragDropped: help = "Let go over it: true if it took it."; break;
                        case ui::graph::Event::DragDone: help = "Its drag is over (event.value: taken)."; break;
                        default: help = "The mouse (these bubble up to the nearest parent that names a function)."; break;
                    }
                    add(std::string(ui::graph::eventXmlName(event)), Events, Input::Handler, where, help);
                }
                return all;
            }();
            return list;
        }

        bool isBox(const Kind kind) {
            switch (kind) {
                case Kind::Pane:
                case Kind::StackPane:
                case Kind::VBox:
                case Kind::HBox:
                case Kind::AnchorPane:
                case Kind::TilePane:
                case Kind::ScrollPane:
                case Kind::Region: return true;
                default: return false;
            }
        }

        bool showsText(const Kind kind) {
            switch (kind) {
                case Kind::Label:
                case Kind::Button:
                case Kind::ToggleButton:
                case Kind::CheckBox:
                case Kind::KeyCap:
                case Kind::TextField:
                case Kind::ComboBox: return true;
                default: return false;
            }
        }

        std::string number(const float value) {
            if (std::isinf(value)) return value > 0 ? "Infinity" : "USE_PREF_SIZE";
            if (value == std::floor(value) && std::fabs(value) < 1e7f) return std::format("{}", static_cast<long long>(value));
            return std::format("{}", value);
        }
    }

    const std::vector<AttributeInfo>& allAttributes() {
        static const std::vector<AttributeInfo> list = [] {
            std::vector<AttributeInfo> all;
            for (const auto& entry : entries()) all.push_back(entry.info);
            return all;
        }();
        return list;
    }

    const AttributeInfo* attributeInfo(const std::string_view name) {
        for (const auto& attribute : allAttributes()) {
            if (attribute.name == name) return &attribute;
        }
        return nullptr;
    }

    bool matters(const AttributeInfo& attribute, const Kind kind, const std::optional<Kind> parent, const bool root) {
        for (const auto& entry : entries()) {
            if (entry.info.name != attribute.name) continue;
            for (const auto& word : entry.where) {
                if (word == "*") return true;
                if (word == "root" && root) return true;
                if (word == "boxes" && isBox(kind)) return true;
                if (word == "texts" && showsText(kind)) return true;
                if (word == ui::graph::kindName(kind)) return true;
                if (word.starts_with("in:") && parent && word.substr(3) == ui::graph::kindName(*parent)) return true;
            }
            return false;
        }
        return false;
    }

    std::string_view groupName(const Group group) {
        switch (group) {
            case Group::Identity: return "Identity";
            case Group::Content: return "Content";
            case Group::Layout: return "Layout";
            case Group::Look: return "Look";
            case Group::Behaviour: return "Behaviour";
            case Group::Events: return "Events";
        }
        return "";
    }

    std::vector<std::string> choicesFor(const Input input) {
        switch (input) {
            case Input::Boolean: return ui::graph::valueNames(ValueType::Boolean);
            case Input::Color: return ui::graph::valueNames(ValueType::Color);
            case Input::Pos: return ui::graph::valueNames(ValueType::Pos);
            case Input::Font: return ui::graph::valueNames(ValueType::Font);
            case Input::Look: return ui::graph::valueNames(ValueType::Look);
            case Input::BarStyle: return ui::graph::valueNames(ValueType::BarStyle);
            case Input::Number: return {"Infinity", "USE_PREF_SIZE"};
            default: return {};
        }
    }

    bool holdsChildren(const Kind kind) {
        switch (kind) {
            case Kind::Pane:
            case Kind::StackPane:
            case Kind::VBox:
            case Kind::HBox:
            case Kind::AnchorPane:
            case Kind::TilePane:
            case Kind::ScrollPane:
            case Kind::Repeat: return true;
            default: return false;
        }
    }

    std::vector<std::pair<std::string, std::string>> startingAttributes(const Kind kind) {
        switch (kind) {
            case Kind::Label: return {{"text", "LABEL"}};
            case Kind::Button: return {{"text", "BUTTON"}};
            case Kind::ToggleButton: return {{"text", "TOGGLE"}};
            case Kind::CheckBox: return {{"text", "OPTION"}};
            case Kind::KeyCap: return {{"text", "E"}};
            case Kind::Slider: return {{"min", "0"}, {"max", "1"}, {"value", "0.5"}};
            case Kind::ComboBox: return {{"items", "ONE, TWO"}, {"value", "1"}};
            case Kind::Bar: return {{"value", "0.5"}, {"prefWidth", "120"}};
            case Kind::Canvas: return {{"prefWidth", "120"}, {"prefHeight", "60"}};
            case Kind::Region: return {{"prefHeight", "8"}};
            case Kind::TextField: return {{"text", ""}, {"maxLength", "24"}};
            case Kind::Include: return {{"source", "item_card"}};
            case Kind::Repeat: return {{"items", "${list}"}};
            default: return {};
        }
    }

    std::string_view kindHelp(const Kind kind) {
        switch (kind) {
            case Kind::Pane: return "Children where their layoutX / layoutY say.";
            case Kind::StackPane: return "Children on top of each other, placed by alignment.";
            case Kind::VBox: return "Children one under another, spacing apart.";
            case Kind::HBox: return "Children side by side.";
            case Kind::AnchorPane: return "Children held at distances from its edges.";
            case Kind::TilePane: return "Children in rows of equal tiles, wrapping.";
            case Kind::ScrollPane: return "One child, scrolled with the mouse wheel.";
            case Kind::Region: return "An empty box: a background, a rule, or a gap.";
            case Kind::Label: return "Words.";
            case Kind::Button: return "Sends onAction when clicked.";
            case Kind::ToggleButton: return "Pressed in or out; onAction with the new value.";
            case Kind::CheckBox: return "Ticked or not; onAction with the new value.";
            case Kind::Slider: return "A value between min and max; onAction as it is dragged.";
            case Kind::ComboBox: return "Picks one of its items; onAction when a new one is picked.";
            case Kind::ImageView: return "A picture: a sprite's name, or a number from the model.";
            case Kind::Bar: return "A fraction, 0 to 1: ticks, cells, a fill or blocks.";
            case Kind::KeyCap: return "A key's name in a small filled box.";
            case Kind::Canvas: return "Drawn by its controller's onDraw every frame.";
            case Kind::TextField: return "One line of text to type; Enter sends onAction.";
            case Kind::Include: return "Another view file's nodes, in its place.";
            case Kind::Repeat: return "Its children once per item of a list.";
        }
        return "";
    }

    std::string valueText(const ui::graph::Value& value, const ValueType type) {
        if (std::holds_alternative<std::monostate>(value)) return {};
        if (const auto* amount = std::get_if<float>(&value)) return number(*amount);
        if (const auto* truth = std::get_if<bool>(&value)) return *truth ? "true" : "false";
        if (const auto* insets = std::get_if<ui::graph::Insets>(&value)) {
            const auto& i = *insets;
            if (i.top == i.right && i.right == i.bottom && i.bottom == i.left) return number(i.top);
            if (i.top == i.bottom && i.left == i.right) return number(i.top) + " " + number(i.right);
            return std::format("{} {} {} {}", number(i.top), number(i.right), number(i.bottom), number(i.left));
        }
        if (const auto* color = std::get_if<nk_color>(&value)) {
            for (const auto& name : ui::graph::valueNames(ValueType::Color)) {
                const auto named = ui::graph::parseColor(name);
                if (named && named->r == color->r && named->g == color->g && named->b == color->b && named->a == color->a) return name;
            }
            return color->a == 255 ? std::format("#{:02x}{:02x}{:02x}", color->r, color->g, color->b)
                                   : std::format("#{:02x}{:02x}{:02x}{:02x}", color->r, color->g, color->b, color->a);
        }
        // a position or a choice: the name that reads as it
        for (const auto& name : ui::graph::valueNames(type)) {
            const auto parsed = ui::graph::parseValue(type, name);
            if (!parsed) continue;
            if (const auto* pos = std::get_if<ui::graph::Pos>(&value); pos && std::holds_alternative<ui::graph::Pos>(*parsed) &&
                                                                         std::get<ui::graph::Pos>(*parsed) == *pos) {
                return name;
            }
            if (const auto* choice = std::get_if<int>(&value); choice && std::holds_alternative<int>(*parsed) && std::get<int>(*parsed) == *choice) {
                return name;
            }
        }
        return "?";
    }
}
