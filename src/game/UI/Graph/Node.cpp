#include "game/UI/Graph/Node.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <utility>

#include "game/UI/UiDraw.h"

// The property table (every name a property has in a view file, the stylesheet and Lua),
// value parsing, and the node's own small operations.

namespace ms::ui::graph {
    namespace {
        using T = ValueType;

        constexpr std::array<PropInfo, PropCount> Props{{
            {Prop::Visible, "visible", "", "visible", T::Boolean},
            {Prop::Managed, "managed", "", "managed", T::Boolean},
            {Prop::Disable, "disable", "", "disable", T::Boolean},
            {Prop::MouseTransparent, "mouseTransparent", "", "mouse_transparent", T::Boolean},
            {Prop::Opacity, "opacity", "-fx-opacity", "opacity", T::Number},
            {Prop::LayoutX, "layoutX", "", "layout_x", T::Number},
            {Prop::LayoutY, "layoutY", "", "layout_y", T::Number},
            {Prop::TranslateX, "translateX", "-fx-translate-x", "translate_x", T::Number},
            {Prop::TranslateY, "translateY", "-fx-translate-y", "translate_y", T::Number},
            {Prop::PrefWidth, "prefWidth", "-fx-pref-width", "pref_width", T::Number},
            {Prop::PrefHeight, "prefHeight", "-fx-pref-height", "pref_height", T::Number},
            {Prop::MinWidth, "minWidth", "-fx-min-width", "min_width", T::Number},
            {Prop::MinHeight, "minHeight", "-fx-min-height", "min_height", T::Number},
            {Prop::MaxWidth, "maxWidth", "-fx-max-width", "max_width", T::Number},
            {Prop::MaxHeight, "maxHeight", "-fx-max-height", "max_height", T::Number},
            {Prop::Padding, "padding", "-fx-padding", "padding", T::Insets},
            {Prop::Spacing, "spacing", "-fx-spacing", "spacing", T::Number},
            {Prop::Hgap, "hgap", "-fx-hgap", "hgap", T::Number},
            {Prop::Vgap, "vgap", "-fx-vgap", "vgap", T::Number},
            {Prop::Alignment, "alignment", "-fx-alignment", "alignment", T::Pos},
            {Prop::FillWidth, "fillWidth", "-fx-fill-width", "fill_width", T::Boolean},
            {Prop::FillHeight, "fillHeight", "-fx-fill-height", "fill_height", T::Boolean},
            {Prop::PrefTileWidth, "prefTileWidth", "-fx-pref-tile-width", "pref_tile_width", T::Number},
            {Prop::PrefTileHeight, "prefTileHeight", "-fx-pref-tile-height", "pref_tile_height", T::Number},
            {Prop::Clip, "clip", "-ms-clip", "clip", T::Boolean},
            {Prop::Margin, "margin", "", "margin", T::Insets},
            {Prop::StackAlignment, "StackPane.alignment", "", "stack_alignment", T::Pos},
            {Prop::Hgrow, "HBox.hgrow", "", "hgrow", T::Boolean},
            {Prop::Vgrow, "VBox.vgrow", "", "vgrow", T::Boolean},
            {Prop::TopAnchor, "AnchorPane.topAnchor", "", "top_anchor", T::Number},
            {Prop::LeftAnchor, "AnchorPane.leftAnchor", "", "left_anchor", T::Number},
            {Prop::RightAnchor, "AnchorPane.rightAnchor", "", "right_anchor", T::Number},
            {Prop::BottomAnchor, "AnchorPane.bottomAnchor", "", "bottom_anchor", T::Number},
            {Prop::Background, "background", "-fx-background-color", "background", T::Color},
            {Prop::Look, "look", "-ms-look", "look", T::Look},
            {Prop::BorderColor, "borderColor", "-fx-border-color", "border_color", T::Color},
            {Prop::BorderWidth, "borderWidth", "-fx-border-width", "border_width", T::Number},
            {Prop::CornerStep, "cornerStep", "-ms-corner-step", "corner_step", T::Number},
            {Prop::Font, "font", "-fx-font", "font", T::Font},
            {Prop::TextFill, "textFill", "-fx-text-fill", "text_fill", T::Color},
            {Prop::Halo, "halo", "-ms-halo", "halo", T::Boolean},
            {Prop::WrapText, "wrapText", "-fx-wrap-text", "wrap_text", T::Boolean},
            {Prop::EdgeColor, "edgeColor", "-ms-edge-color", "edge_color", T::Color},
            {Prop::PressOffset, "pressOffset", "-ms-press-offset", "press_offset", T::Number},
            {Prop::OffColor, "offColor", "-ms-off-color", "off_color", T::Color},
            {Prop::Tint, "tint", "-ms-tint", "tint", T::Color},
            {Prop::MarkColor, "markColor", "-ms-mark-color", "mark_color", T::Color},
            {Prop::MarkSize, "markSize", "-ms-mark-size", "mark_size", T::Number},
            {Prop::BarStyle, "barStyle", "-ms-bar-style", "bar_style", T::BarStyle},
            {Prop::Cells, "cells", "-ms-cells", "cells", T::Number},
            {Prop::ImageScale, "imageScale", "-ms-image-scale", "image_scale", T::Number},
            {Prop::ImageBottom, "imageBottom", "-ms-image-bottom", "image_bottom", T::Boolean},
            {Prop::Min, "min", "", "min", T::Number},
            {Prop::Max, "max", "", "max", T::Number},
            {Prop::Step, "blockIncrement", "", "step", T::Number},
            {Prop::MaxLength, "maxLength", "", "max_length", T::Number},
            {Prop::PrefColumns, "prefColumns", "-fx-pref-columns", "pref_columns", T::Number},
        }};

        // other names a view file may use (JavaFX spells margins per pane)
        constexpr std::array<std::pair<std::string_view, Prop>, 5> XmlAliases{{
            {"StackPane.margin", Prop::Margin},
            {"VBox.margin", Prop::Margin},
            {"HBox.margin", Prop::Margin},
            {"TilePane.margin", Prop::Margin},
            {"step", Prop::Step},
        }};

        constexpr std::array<std::pair<std::string_view, nk_color>, 26> Palette{{
            {"background", draw::Background}, {"panel-fill", draw::PanelFill}, {"panel-dither", draw::PanelDither},
            {"panel-border", draw::PanelBorder}, {"slot-fill", draw::SlotFill}, {"slot-border", draw::SlotBorder},
            {"slot-empty", draw::SlotEmpty}, {"rule", draw::Rule}, {"cyan", draw::Cyan}, {"cyan-mid", draw::CyanMid},
            {"cyan-deep", draw::CyanDeep}, {"halo", draw::Halo}, {"ink", draw::Ink}, {"text", draw::Text},
            {"text-dim", draw::TextDim}, {"label", draw::Label}, {"bar-off", draw::BarOff}, {"hull-off", draw::HullOff},
            {"better", draw::Better}, {"worse", draw::Worse}, {"warn", draw::Warn}, {"dim", draw::Dim},
            {"backing", draw::Backing}, {"clear", draw::Clear}, {"transparent", draw::Clear}, {"white", draw::White},
        }};

        constexpr std::array<std::pair<std::string_view, FontId>, 8> Fonts{{
            {"body", FontId::Body}, {"small", FontId::Small}, {"label", FontId::Label}, {"label-bold", FontId::LabelBold},
            {"number", FontId::Number}, {"number-large", FontId::NumberLarge}, {"title", FontId::Title}, {"mono", FontId::Mono},
        }};

        constexpr std::array<std::pair<std::string_view, Pos>, 12> Positions{{
            {"baseline_left", {0.f, -1.f}}, {"baseline_center", {0.5f, -1.f}}, {"baseline_right", {1.f, -1.f}},
            {"top_left", {0.f, 0.f}}, {"top_center", {0.5f, 0.f}}, {"top_right", {1.f, 0.f}},
            {"center_left", {0.f, 0.5f}}, {"center", {0.5f, 0.5f}}, {"center_right", {1.f, 0.5f}},
            {"bottom_left", {0.f, 1.f}}, {"bottom_center", {0.5f, 1.f}}, {"bottom_right", {1.f, 1.f}},
        }};

        constexpr std::array<std::string_view, EventCount> EventNames{
            "onAction", "onMouseEntered", "onMouseExited", "onMousePressed", "onMouseReleased", "onMouseClicked",
            "onScroll", "onDragDetected", "onDragOver", "onDragDropped", "onDragDone", "onDraw", "onMouseMoved",
            "onDragEntered", "onDragExited",
        };

        struct KindInfo {
            std::string_view name;
            std::string_view styleClass;
        };
        constexpr std::array<KindInfo, KindCount> Kinds{{
            {"Pane", ""}, {"StackPane", ""}, {"VBox", ""}, {"HBox", ""}, {"AnchorPane", ""}, {"TilePane", ""},
            {"ScrollPane", "scroll-pane"}, {"Region", ""}, {"Label", "label"}, {"Button", "button"},
            {"ToggleButton", "toggle-button"}, {"CheckBox", "check-box"}, {"Slider", "slider"}, {"ComboBox", "combo-box"},
            {"ImageView", "image-view"}, {"Bar", "bar"}, {"KeyCap", "key-cap"}, {"Canvas", "canvas"},
            {"TextField", "text-field"}, {"Include", ""}, {"Repeat", ""},
        }};

        std::string lower(std::string_view text) {
            std::string result(text);
            for (auto& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return result;
        }

        std::string_view trim(std::string_view text) {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos) return {};
            return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
        }

        std::optional<float> parseNumber(std::string_view text) {
            text = trim(text);
            if (text.ends_with("px")) text.remove_suffix(2);
            const auto word = lower(text);
            if (word == "infinity" || word == "max_value") return Infinite;
            // JavaFX's USE_PREF_SIZE: as big as it prefers, no bigger
            if (word == "-infinity" || word == "use_pref_size" || word == "pref") return -Infinite;
            float value = 0.f;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
            return value;
        }

        // the same name, whatever the case, '-' and '_' alike ("CENTER_LEFT" is "center-left")
        bool sameName(const std::string_view a, const std::string_view b) {
            if (a.size() != b.size()) return false;
            for (std::size_t i = 0; i < a.size(); ++i) {
                const auto x = static_cast<char>(std::tolower(static_cast<unsigned char>(a[i] == '-' ? '_' : a[i])));
                const auto y = static_cast<char>(std::tolower(static_cast<unsigned char>(b[i] == '-' ? '_' : b[i])));
                if (x != y) return false;
            }
            return true;
        }

        // bindings read colours and positions every frame: no strings made here
        template<typename V, std::size_t N>
        std::optional<V> lookUp(const std::array<std::pair<std::string_view, V>, N>& table, const std::string_view text) {
            const auto key = trim(text);
            for (const auto& [name, value] : table) {
                if (sameName(name, key)) return value;
            }
            return std::nullopt;
        }

        // the value it is set to, or the stylesheet's, or nothing
        const Value& pick(const Node& node, const Prop prop) {
            const auto index = static_cast<std::size_t>(prop);
            const auto& own = node.set[index];
            return std::holds_alternative<std::monostate>(own) ? node.styled[index] : own;
        }
    }

    const PropInfo& info(const Prop prop) { return Props[static_cast<std::size_t>(prop)]; }

    const PropInfo* propByXml(const std::string_view name) {
        for (const auto& entry : Props) {
            if (entry.xml == name) return &entry;
        }
        for (const auto& [alias, prop] : XmlAliases) {
            if (alias == name) return &info(prop);
        }
        return nullptr;
    }

    const PropInfo* propByCss(const std::string_view name) {
        for (const auto& entry : Props) {
            if (!entry.css.empty() && entry.css == name) return &entry;
        }
        return nullptr;
    }

    const PropInfo* propByLua(const std::string_view name) {
        for (const auto& entry : Props) {
            if (entry.lua == name) return &entry;
        }
        return nullptr;
    }

    std::optional<nk_color> parseColor(std::string_view text) {
        text = trim(text);
        if (const auto named = lookUp(Palette, text)) return named;
        if (sameName(text, "none")) return draw::Clear;
        // an item kind's colours: "projectile", "modifier-fill"... (UiDraw.cpp's colorsOf)
        constexpr std::pair<std::string_view, draw::Kind> ItemKinds[] = {
            {"projectile", draw::Kind::Projectile}, {"modifier", draw::Kind::Modifier}, {"multicast", draw::Kind::Multicast},
            {"trigger", draw::Kind::Trigger},       {"utility", draw::Kind::Utility},   {"turret", draw::Kind::Turret},
        };
        for (const auto& [name, kind] : ItemKinds) {
            if (sameName(text, name)) return draw::colorsOf(kind).line;
            if (text.size() == name.size() + 5 && sameName(text.substr(0, name.size()), name) && sameName(text.substr(name.size()), "-fill")) {
                return draw::colorsOf(kind).fill;
            }
        }
        if ((text.size() != 7 && text.size() != 9) || text.front() != '#') return std::nullopt;
        std::uint32_t value = 0;
        const auto digits = text.substr(1);
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value, 16);
        if (error != std::errc{} || end != digits.data() + digits.size()) return std::nullopt;
        if (digits.size() == 6) value = (value << 8u) | 0xFFu;
        return nk_color{static_cast<nk_byte>(value >> 24u), static_cast<nk_byte>(value >> 16u), static_cast<nk_byte>(value >> 8u),
                        static_cast<nk_byte>(value)};
    }

    std::optional<Value> parseValue(const ValueType type, const std::string_view text) {
        switch (type) {
            case ValueType::Number:
                if (const auto number = parseNumber(text)) return Value{*number};
                return std::nullopt;
            case ValueType::Boolean: {
                const auto word = lower(trim(text));
                if (word == "true" || word == "always" || word == "sometimes") return Value{true};
                if (word == "false" || word == "never") return Value{false};
                return std::nullopt;
            }
            case ValueType::Color:
                if (const auto color = parseColor(text)) return Value{*color};
                return std::nullopt;
            case ValueType::Insets: {
                std::vector<float> numbers;
                std::string_view rest = trim(text);
                while (!rest.empty()) {
                    const auto end = rest.find_first_of(" \t,");
                    const auto number = parseNumber(rest.substr(0, end));
                    if (!number) return std::nullopt;
                    numbers.push_back(*number);
                    if (end == std::string_view::npos) break;
                    rest = trim(rest.substr(end + 1));
                }
                // as CSS writes them: all; top/bottom and left/right; top right bottom left
                if (numbers.size() == 1) return Value{Insets{numbers[0], numbers[0], numbers[0], numbers[0]}};
                if (numbers.size() == 2) return Value{Insets{numbers[0], numbers[1], numbers[0], numbers[1]}};
                if (numbers.size() == 4) return Value{Insets{numbers[0], numbers[1], numbers[2], numbers[3]}};
                return std::nullopt;
            }
            case ValueType::Pos:
                if (const auto pos = lookUp(Positions, text)) return Value{*pos};
                return std::nullopt;
            case ValueType::Look: {
                const auto word = lower(trim(text));
                if (word == "none") return Value{static_cast<int>(Look::None)};
                if (word == "glass") return Value{static_cast<int>(Look::Glass)};
                if (word == "solid") return Value{static_cast<int>(Look::Solid)};
                if (word == "dashed") return Value{static_cast<int>(Look::Dashed)};
                return std::nullopt;
            }
            case ValueType::Font:
                if (const auto font = lookUp(Fonts, text)) return Value{static_cast<int>(*font)};
                return std::nullopt;
            case ValueType::BarStyle: {
                const auto word = lower(trim(text));
                if (word == "ticks") return Value{static_cast<int>(BarStyle::Ticks)};
                if (word == "cells") return Value{static_cast<int>(BarStyle::Cells)};
                if (word == "fill") return Value{static_cast<int>(BarStyle::Fill)};
                if (word == "blocks") return Value{static_cast<int>(BarStyle::Blocks)};
                if (word == "blocks-left" || word == "blocks_left") return Value{static_cast<int>(BarStyle::BlocksLeft)};
                return std::nullopt;
            }
        }
        return std::nullopt;
    }

    std::vector<std::string> valueNames(const ValueType type) {
        std::vector<std::string> names;
        switch (type) {
            case ValueType::Boolean: names = {"true", "false"}; break;
            case ValueType::Color:
                for (const auto& [name, color] : Palette) {
                    if (name != "clear") names.emplace_back(name);
                }
                for (const char* kind : {"projectile", "modifier", "multicast", "trigger", "utility", "turret"}) {
                    names.emplace_back(kind);
                    names.emplace_back(std::string(kind) + "-fill");
                }
                break;
            case ValueType::Pos:
                // as view files write them: TOP_LEFT
                for (const auto& [name, pos] : Positions) {
                    std::string upper(name);
                    for (auto& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    names.push_back(std::move(upper));
                }
                break;
            case ValueType::Font:
                for (const auto& [name, font] : Fonts) names.emplace_back(name);
                break;
            case ValueType::Look: names = {"glass", "solid", "dashed", "none"}; break;
            case ValueType::BarStyle: names = {"ticks", "cells", "fill", "blocks", "blocks-left"}; break;
            case ValueType::Number:
            case ValueType::Insets: break;
        }
        return names;
    }

    std::string_view eventXmlName(const Event event) { return EventNames[static_cast<std::size_t>(event)]; }

    std::optional<Event> eventByXml(const std::string_view name) {
        for (std::size_t i = 0; i < EventNames.size(); ++i) {
            if (EventNames[i] == name) return static_cast<Event>(i);
        }
        return std::nullopt;
    }

    std::string Path::text() const {
        std::string result = negated ? "!" : "";
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (i > 0) result += '.';
            result += keys[i];
        }
        return result;
    }

    const Path* Template::single() const {
        if (parts.size() != 1 || !parts[0].literal.empty() || !parts[0].path) return nullptr;
        return &*parts[0].path;
    }

    // ---- Node ----

    const Value& Node::valueOf(const Prop prop) const { return pick(*this, prop); }

    float Node::number(const Prop prop, const float fallback) const {
        const auto& value = pick(*this, prop);
        if (const auto* number = std::get_if<float>(&value)) return *number;
        if (const auto* integer = std::get_if<int>(&value)) return static_cast<float>(*integer);
        return fallback;
    }

    std::optional<float> Node::optionalNumber(const Prop prop) const {
        const auto& value = pick(*this, prop);
        if (const auto* number = std::get_if<float>(&value)) return *number;
        return std::nullopt;
    }

    bool Node::flag(const Prop prop, const bool fallback) const {
        const auto& value = pick(*this, prop);
        if (const auto* truth = std::get_if<bool>(&value)) return *truth;
        return fallback;
    }

    nk_color Node::color(const Prop prop, const nk_color fallback) const {
        const auto& value = pick(*this, prop);
        if (const auto* color = std::get_if<nk_color>(&value)) return *color;
        return fallback;
    }

    Insets Node::insets(const Prop prop) const {
        const auto& value = pick(*this, prop);
        if (const auto* insets = std::get_if<Insets>(&value)) return *insets;
        return {};
    }

    Pos Node::pos(const Prop prop, const Pos fallback) const {
        const auto& value = pick(*this, prop);
        if (const auto* pos = std::get_if<Pos>(&value)) return *pos;
        return fallback;
    }

    int Node::choice(const Prop prop, const int fallback) const {
        const auto& value = pick(*this, prop);
        if (const auto* integer = std::get_if<int>(&value)) return *integer;
        return fallback;
    }

    void Node::setValue(const Prop prop, Value value) { set[static_cast<std::size_t>(prop)] = std::move(value); }

    bool Node::disabled() const {
        for (const auto* node = this; node; node = node->parent) {
            if (node->flag(Prop::Disable)) return true;
        }
        return false;
    }

    bool Node::hasClass(const std::string_view name) const { return std::ranges::find(classes, name) != classes.end(); }

    void Node::addClass(const std::string_view name) {
        if (hasClass(name)) return;
        classes.emplace_back(name);
        restyle();
    }

    void Node::removeClass(const std::string_view name) {
        const auto found = std::ranges::find(classes, name);
        if (found == classes.end()) return;
        classes.erase(found);
        restyle();
    }

    void Node::restyle() {
        styleDirty = true;
        for (auto& child : children) child->restyle();
        for (auto& child : repeatTemplate) child->restyle();
    }

    Node* Node::find(const std::string_view wanted) {
        if (id == wanted) return this;
        for (auto& child : children) {
            if (auto* found = child->find(wanted)) return found;
        }
        return nullptr;
    }

    std::weak_ptr<bool> Node::token() {
        if (!life) life = std::make_shared<bool>(true);
        return life;
    }

    std::optional<Kind> kindByName(const std::string_view name) {
        for (std::size_t i = 0; i < Kinds.size(); ++i) {
            if (Kinds[i].name == name) return static_cast<Kind>(i);
        }
        return std::nullopt;
    }

    std::string_view kindName(const Kind kind) { return Kinds[static_cast<std::size_t>(kind)].name; }

    std::string_view kindClass(const Kind kind) { return Kinds[static_cast<std::size_t>(kind)].styleClass; }

    std::unique_ptr<Node> clone(const Node& node) {
        auto copy = std::make_unique<Node>();
        copy->kind = node.kind;
        copy->id = node.id;
        copy->classes = node.classes;
        copy->line = node.line;
        copy->viewLine = node.viewLine;
        copy->set = node.set;
        copy->inlineStyle = node.inlineStyle;
        copy->text = node.text;
        copy->value = node.value;
        copy->selected = node.selected;
        copy->items = node.items;
        copy->image = node.image;
        copy->tooltip = node.tooltip;
        copy->includeSource = node.includeSource;
        copy->handlers = node.handlers;
        copy->bindings = node.bindings;
        copy->repeatItems = node.repeatItems;
        copy->repeatIndex = node.repeatIndex;
        for (const auto& child : node.children) {
            auto inner = clone(*child);
            inner->parent = copy.get();
            copy->children.push_back(std::move(inner));
        }
        for (const auto& child : node.repeatTemplate) copy->repeatTemplate.push_back(clone(*child));
        return copy;
    }
}
