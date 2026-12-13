#include "game/UI/Graph/Layout.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <SFML/Graphics/Sprite.hpp>

namespace ms::ui::graph {
    namespace {
        // the layout pass under way: sizes worked out in it are kept on the nodes until the next
        std::uint32_t currentPass = 1;

        constexpr float CheckGap = 8.f;   // between a CheckBox's box and its words
        constexpr float ComboArrow = 22.f; // a ComboBox's arrow on the right
        constexpr float SliderWidth = 120.f;

        const draw::Font& fontOf(const Node& node, const Toolkit& toolkit) {
            return toolkit.font(static_cast<FontId>(node.choice(Prop::Font, static_cast<int>(FontId::Body))));
        }

        float baselineOffset(const Node& node, const Toolkit& toolkit);

        // `value` kept between the node's min and max; a max of USE_PREF_SIZE keeps it at `pref`
        float clampTo(const float value, const std::optional<float> min, const std::optional<float> max, const float pref) {
            float result = value;
            if (max) result = *max < 0.f ? std::min(result, pref) : std::min(result, *max);
            if (min) result = std::max(result, *min < 0.f ? pref : *min);
            return std::max(0.f, result);
        }

        float clampWidth(const Node& node, const float value, const float pref) {
            return clampTo(value, node.optionalNumber(Prop::MinWidth), node.optionalNumber(Prop::MaxWidth), pref);
        }

        float clampHeight(const Node& node, const float value, const float pref) {
            return clampTo(value, node.optionalNumber(Prop::MinHeight), node.optionalNumber(Prop::MaxHeight), pref);
        }

        // set prefWidth / prefHeight (a negative one is "use the computed size")
        std::optional<float> preferred(const Node& node, const Prop prop) {
            const auto value = node.optionalNumber(prop);
            if (!value || *value < 0.f || !std::isfinite(*value)) return std::nullopt;
            return value;
        }

        // As JavaFX's: labels, buttons, check boxes, key caps and images keep their preferred
        // size unless given a maxWidth / maxHeight (Infinity); panes and the other controls
        // grow to what their parent gives them.
        bool growsByDefault(const Kind kind) {
            switch (kind) {
                case Kind::Label:
                case Kind::Button:
                case Kind::ToggleButton:
                case Kind::CheckBox:
                case Kind::KeyCap:
                case Kind::ImageView: return false;
                default: return true;
            }
        }

        // a parent stretches a child up to `available` unless the child's max says otherwise
        bool stretchesWidth(const Node& child) {
            const auto max = child.optionalNumber(Prop::MaxWidth);
            return max ? *max > 0.f : growsByDefault(child.kind);
        }

        bool stretchesHeight(const Node& child) {
            const auto max = child.optionalNumber(Prop::MaxHeight);
            return max ? *max > 0.f : growsByDefault(child.kind);
        }

        bool infiniteMax(const Node& child, const Prop prop) {
            const auto max = child.optionalNumber(prop);
            return max && std::isinf(*max) && *max > 0.f;
        }

        float spriteSide(const Node& node, const Toolkit& toolkit, const bool wide) {
            const auto* sprite = toolkit.picture(node.image);
            if (!sprite) return 0.f;
            const auto rect = sprite->getTextureRect();
            const float scale = std::max(1.f, node.number(Prop::ImageScale, 1.f));
            return static_cast<float>(std::abs(wide ? rect.size.x : rect.size.y)) * scale;
        }

        // every managed child (a Repeat's copies in its place), without making a list
        template<typename N, typename F>
        void eachManaged(N& node, F&& each) {
            for (auto& child : node.children) {
                if (child->kind == Kind::Repeat) {
                    if (child->shown()) eachManaged(*child, each);
                } else if (child->managed()) {
                    each(*child);
                }
            }
        }

        std::vector<const Node*> managedChildren(const Node& node) {
            std::vector<const Node*> list;
            eachManaged(node, [&](const Node& child) { list.push_back(&child); });
            return list;
        }

        std::vector<Node*> managedChildren(Node& node) {
            std::vector<Node*> list;
            eachManaged(node, [&](Node& child) { list.push_back(&child); });
            return list;
        }

        // a TilePane's tile: prefTileWidth/Height, else the largest child's
        // the tiles' size in a row `width` wide: fillWidth="true" stretches them to fill the row
        // (as many as fit at their preferred width), each as much taller as it is wider
        std::pair<float, float> tileSize(const Node& node, const Toolkit& toolkit);
        std::pair<float, float> tilesIn(const Node& node, const float width, const Toolkit& toolkit, int& perRow) {
            auto [tile, tall] = tileSize(node, toolkit);
            const float hgap = node.number(Prop::Hgap);
            perRow = std::max(1, static_cast<int>((width + hgap) / std::max(1.f, tile + hgap)));
            if (node.flag(Prop::FillWidth, false)) {
                const float wide = std::floor((width - static_cast<float>(perRow - 1) * hgap) / static_cast<float>(perRow));
                if (wide > tile) {
                    tall += wide - tile;
                    tile = wide;
                }
            }
            return {tile, tall};
        }

        std::pair<float, float> tileSize(const Node& node, const Toolkit& toolkit) {
            float width = node.number(Prop::PrefTileWidth, -1.f);
            float height = node.number(Prop::PrefTileHeight, -1.f);
            if (width < 0.f || height < 0.f) {
                float widest = 0.f, tallest = 0.f;
                for (const auto* child : managedChildren(node)) {
                    const float w = prefWidth(*child, toolkit);
                    widest = std::max(widest, w);
                    tallest = std::max(tallest, prefHeight(*child, w, toolkit));
                }
                if (width < 0.f) width = widest;
                if (height < 0.f) height = tallest;
            }
            return {width, height};
        }

        float contentWidth(const Node& node, const Toolkit& toolkit) {
            const auto& font = fontOf(node, toolkit);
            switch (node.kind) {
                case Kind::Label:
                case Kind::Button:
                case Kind::ToggleButton: return std::ceil(textWidth(node, toolkit));
                case Kind::CheckBox: {
                    const float box = node.number(Prop::MarkSize, 16.f);
                    return node.text.empty() ? box : box + CheckGap + std::ceil(textWidth(node, toolkit));
                }
                case Kind::Slider: return SliderWidth;
                case Kind::ComboBox: {
                    float widest = 0.f;
                    for (const auto& item : node.items) widest = std::max(widest, font.width(item));
                    return std::ceil(widest) + ComboArrow;
                }
                case Kind::KeyCap: return std::round(textWidth(node, toolkit) + 10.f);
                case Kind::TextField: return std::max(80.f, std::ceil(textWidth(node, toolkit)) + 4.f);
                case Kind::ImageView: return spriteSide(node, toolkit, true);
                case Kind::Pane: {
                    float right = 0.f;
                    eachManaged(node, [&](const Node& child) { right = std::max(right, child.number(Prop::LayoutX) + prefWidth(child, toolkit)); });
                    return right;
                }
                case Kind::StackPane:
                case Kind::VBox:
                case Kind::ScrollPane: {
                    float widest = 0.f;
                    eachManaged(node, [&](const Node& child) {
                        widest = std::max(widest, prefWidth(child, toolkit) + child.insets(Prop::Margin).width());
                    });
                    return widest;
                }
                case Kind::AnchorPane: {
                    float widest = 0.f;
                    for (const auto* child : managedChildren(node)) {
                        widest = std::max(widest, child->number(Prop::LeftAnchor) + prefWidth(*child, toolkit) +
                                                      child->number(Prop::RightAnchor));
                    }
                    return widest;
                }
                case Kind::HBox: {
                    float total = 0.f;
                    int count = 0;
                    eachManaged(node, [&](const Node& child) {
                        total += prefWidth(child, toolkit) + child.insets(Prop::Margin).width();
                        ++count;
                    });
                    if (count > 1) total += node.number(Prop::Spacing) * static_cast<float>(count - 1);
                    return total;
                }
                case Kind::TilePane: {
                    auto count = managedChildren(node).size();
                    if (count == 0) return 0.f;
                    // as one row, or as many tiles across as prefColumns says
                    if (const auto columns = node.optionalNumber(Prop::PrefColumns); columns && *columns >= 1.f) {
                        count = std::min(count, static_cast<std::size_t>(*columns));
                    }
                    const auto [tile, tall] = tileSize(node, toolkit);
                    (void)tall;
                    return tile * static_cast<float>(count) + node.number(Prop::Hgap) * static_cast<float>(count - 1);
                }
                default: return 0.f;
            }
        }

        float contentHeight(const Node& node, const float width, const Toolkit& toolkit) {
            const auto& font = fontOf(node, toolkit);
            switch (node.kind) {
                case Kind::Label: {
                    const auto lines = node.flag(Prop::WrapText) ? linesOf(node, width, toolkit).size() : 1;
                    return lineHeight(font) * static_cast<float>(std::max<std::size_t>(1, lines));
                }
                case Kind::Button:
                case Kind::ToggleButton:
                case Kind::ComboBox:
                case Kind::TextField: return lineHeight(font);
                case Kind::CheckBox: return std::max(node.number(Prop::MarkSize, 16.f), node.text.empty() ? 0.f : lineHeight(font));
                case Kind::Slider: return 18.f;
                case Kind::KeyCap: return font.cap + 6.f;
                case Kind::ImageView: return spriteSide(node, toolkit, false);
                case Kind::Pane: {
                    float bottom = 0.f;
                    for (const auto* child : managedChildren(node)) {
                        const float w = prefWidth(*child, toolkit);
                        bottom = std::max(bottom, child->number(Prop::LayoutY) + prefHeight(*child, w, toolkit));
                    }
                    return bottom;
                }
                case Kind::StackPane:
                case Kind::ScrollPane: {
                    float tallest = 0.f;
                    for (const auto* child : managedChildren(node)) {
                        const auto margin = child->insets(Prop::Margin);
                        const float w = std::min(prefWidth(*child, toolkit), std::max(0.f, width - margin.width()));
                        tallest = std::max(tallest, prefHeight(*child, w, toolkit) + margin.height());
                    }
                    return tallest;
                }
                case Kind::AnchorPane: {
                    float tallest = 0.f;
                    for (const auto* child : managedChildren(node)) {
                        const float w = prefWidth(*child, toolkit);
                        tallest = std::max(tallest, child->number(Prop::TopAnchor) + prefHeight(*child, w, toolkit) +
                                                        child->number(Prop::BottomAnchor));
                    }
                    return tallest;
                }
                case Kind::VBox: {
                    const bool fill = node.flag(Prop::FillWidth, true);
                    float total = 0.f;
                    int count = 0;
                    eachManaged(node, [&](const Node& child) {
                        const auto margin = child.insets(Prop::Margin);
                        const float available = std::max(0.f, width - margin.width());
                        const float pref = prefWidth(child, toolkit);
                        const float w = fill && stretchesWidth(child) ? clampWidth(child, available, pref) : std::min(pref, available);
                        total += prefHeight(child, w, toolkit) + margin.height();
                        ++count;
                    });
                    if (count > 1) total += node.number(Prop::Spacing) * static_cast<float>(count - 1);
                    return total;
                }
                case Kind::HBox: {
                    const auto children = managedChildren(node);
                    if (node.pos(Prop::Alignment).y < 0.f) {
                        // on one baseline: as deep as the deepest baseline, plus what hangs below it
                        float deepest = 0.f, below = 0.f;
                        for (const auto* child : children) {
                            const float w = prefWidth(*child, toolkit);
                            const float offset = baselineOffset(*child, toolkit) + child->insets(Prop::Margin).top;
                            deepest = std::max(deepest, offset);
                            below = std::max(below, prefHeight(*child, w, toolkit) + child->insets(Prop::Margin).top - offset);
                        }
                        return deepest + below;
                    }
                    float tallest = 0.f;
                    for (const auto* child : children) {
                        const float w = prefWidth(*child, toolkit);
                        tallest = std::max(tallest, prefHeight(*child, w, toolkit) + child->insets(Prop::Margin).height());
                    }
                    return tallest;
                }
                case Kind::TilePane: {
                    const auto count = managedChildren(node).size();
                    if (count == 0) return 0.f;
                    int perRow = 1;
                    const auto [tile, tall] = tilesIn(node, width, toolkit, perRow);
                    const auto rows = (count + static_cast<std::size_t>(perRow) - 1) / static_cast<std::size_t>(perRow);
                    return tall * static_cast<float>(rows) + node.number(Prop::Vgap) * static_cast<float>(rows - 1);
                }
                default: return 0.f;
            }
        }

        // how far below its top a node's text sits (its baseline), laid out at its preferred size
        float baselineOffset(const Node& node, const Toolkit& toolkit) {
            const auto pad = node.insets(Prop::Padding);
            const auto& font = fontOf(node, toolkit);
            switch (node.kind) {
                case Kind::Label:
                case Kind::Button:
                case Kind::ToggleButton: return pad.top + std::round((lineHeight(font) + font.cap) / 2.f);
                case Kind::KeyCap: return pad.top + font.cap + 3.f;
                default: return prefHeight(node, prefWidth(node, toolkit), toolkit);
            }
        }

        void place(Node& child, const float x, const float y, const float width, const float height, const Toolkit& toolkit) {
            layout(child, std::round(x), std::round(y), std::round(width), std::round(height), toolkit);
        }

        // a box (cx, cy, cw, ch) laid out as a VBox (vertical) or HBox lays out its children
        void layoutBox(Node& node, const bool vertical, const float cx, const float cy, const float cw, const float ch,
                       const Toolkit& toolkit) {
            const auto children = managedChildren(node);
            if (children.empty()) return;
            const float spacing = node.number(Prop::Spacing);
            auto align = node.pos(Prop::Alignment);
            // BASELINE_*: an HBox's texts on one line, whatever their fonts
            const bool baseline = !vertical && align.y < 0.f;
            if (align.y < 0.f) align.y = 0.f;
            float deepest = 0.f;
            if (baseline) {
                for (const auto* child : children) deepest = std::max(deepest, baselineOffset(*child, toolkit) + child->insets(Prop::Margin).top);
            }
            const bool fill = node.flag(vertical ? Prop::FillWidth : Prop::FillHeight, true);
            const float across = vertical ? cw : ch;
            std::vector<float> along(children.size()), wide(children.size());
            float total = spacing * static_cast<float>(children.size() - 1);
            int growing = 0;
            for (std::size_t i = 0; i < children.size(); ++i) {
                const auto& child = *children[i];
                const auto margin = child.insets(Prop::Margin);
                if (vertical) {
                    const float available = std::max(0.f, across - margin.width());
                    const float pref = prefWidth(child, toolkit);
                    wide[i] = fill && stretchesWidth(child) ? clampWidth(child, available, pref) : std::min(pref, available);
                    along[i] = prefHeight(child, wide[i], toolkit);
                    total += along[i] + margin.height();
                    if (child.flag(Prop::Vgrow)) ++growing;
                } else {
                    along[i] = prefWidth(child, toolkit);
                    const float available = std::max(0.f, across - margin.height());
                    const float pref = prefHeight(child, along[i], toolkit);
                    wide[i] = fill && !baseline && stretchesHeight(child) ? clampHeight(child, available, pref) : std::min(pref, available);
                    total += along[i] + margin.width();
                    if (child.flag(Prop::Hgrow)) ++growing;
                }
            }
            const float room = (vertical ? ch : cw) - total;
            float start = 0.f;
            if (room > 0.f && growing > 0) {
                const float share = room / static_cast<float>(growing);
                for (std::size_t i = 0; i < children.size(); ++i) {
                    const auto& child = *children[i];
                    if (!child.flag(vertical ? Prop::Vgrow : Prop::Hgrow)) continue;
                    // it grows as far as its max lets it (a label or button only with maxWidth="Infinity")
                    if (vertical ? stretchesHeight(child) : stretchesWidth(child)) {
                        along[i] = vertical ? clampHeight(child, along[i] + share, along[i]) : clampWidth(child, along[i] + share, along[i]);
                    }
                }
            } else if (room > 0.f) {
                start = room * (vertical ? align.y : align.x);
            }
            float at = (vertical ? cy : cx) + start;
            for (std::size_t i = 0; i < children.size(); ++i) {
                auto& child = *children[i];
                const auto margin = child.insets(Prop::Margin);
                if (vertical) {
                    const float space = std::max(0.f, across - margin.width());
                    const float x = cx + margin.left + (space - wide[i]) * align.x;
                    place(child, x, at + margin.top, wide[i], along[i], toolkit);
                    at += along[i] + margin.height() + spacing;
                } else {
                    const float space = std::max(0.f, across - margin.height());
                    const float y = baseline ? cy + deepest - baselineOffset(child, toolkit)
                                             : cy + margin.top + (space - wide[i]) * align.y;
                    place(child, at + margin.left, y, along[i], wide[i], toolkit);
                    at += along[i] + margin.width() + spacing;
                }
            }
        }
    }

    void eachChild(Node& node, const std::function<void(Node&)>& each) {
        for (auto& child : node.children) {
            if (child->kind == Kind::Repeat) {
                if (child->shown()) eachChild(*child, each);
            } else {
                each(*child);
            }
        }
    }

    void eachChild(const Node& node, const std::function<void(const Node&)>& each) {
        for (const auto& child : node.children) {
            if (child->kind == Kind::Repeat) {
                if (child->shown()) eachChild(*child, each);
            } else {
                each(*child);
            }
        }
    }

    float lineHeight(const draw::Font& font) { return std::ceil(font.height()); }

    std::vector<std::string> linesOf(const Node& node, const float width, const Toolkit& toolkit) {
        if (node.text.empty()) return {};
        if (!node.flag(Prop::WrapText) || width <= 0.f) return {node.text};
        const auto pad = node.insets(Prop::Padding);
        return draw::wrap(fontOf(node, toolkit), node.text, std::max(1.f, width - pad.width()));
    }

    float textWidth(const Node& node, const Toolkit& toolkit) {
        const int font = node.choice(Prop::Font, static_cast<int>(FontId::Body));
        if (font != node.measuredFont || node.text != node.measuredText) {
            node.measuredWidth = toolkit.font(static_cast<FontId>(font)).width(node.text);
            node.measuredText = node.text;
            node.measuredFont = font;
        }
        return node.measuredWidth;
    }

    float prefWidth(const Node& node, const Toolkit& toolkit) {
        if (node.pass != currentPass) {
            node.pass = currentPass;
            node.passPrefWidth = -1.f;
            node.passHeightFor = -1.f;
        }
        if (node.passPrefWidth >= 0.f) return node.passPrefWidth;
        const auto pad = node.insets(Prop::Padding);
        float pref = 0.f;
        if (const auto set = preferred(node, Prop::PrefWidth)) pref = *set;
        else pref = contentWidth(node, toolkit) + pad.width();
        node.passPrefWidth = clampWidth(node, pref, pref);
        return node.passPrefWidth;
    }

    float prefHeight(const Node& node, const float width, const Toolkit& toolkit) {
        if (node.pass != currentPass) {
            node.pass = currentPass;
            node.passPrefWidth = -1.f;
            node.passHeightFor = -1.f;
        }
        if (node.passHeightFor == width) return node.passPrefHeight;
        float result = 0.f;
        if (const auto set = preferred(node, Prop::PrefHeight)) {
            result = clampHeight(node, *set, *set);
        } else {
            const auto pad = node.insets(Prop::Padding);
            const float computed = contentHeight(node, std::max(0.f, width - pad.width()), toolkit) + pad.height();
            result = clampHeight(node, computed, computed);
        }
        node.passHeightFor = width;
        node.passPrefHeight = result;
        return result;
    }

    void layoutView(Node& root, const float width, const float height, const Toolkit& toolkit) {
        ++currentPass;
        layout(root, 0.f, 0.f, width, height, toolkit);
    }

    void layout(Node& node, const float x, const float y, const float width, const float height, const Toolkit& toolkit) {
        node.x = x + node.number(Prop::TranslateX);
        node.y = y + node.number(Prop::TranslateY);
        node.width = width;
        node.height = height;
        const auto pad = node.insets(Prop::Padding);
        const float cx = node.x + pad.left;
        const float cy = node.y + pad.top;
        const float cw = std::max(0.f, width - pad.width());
        const float ch = std::max(0.f, height - pad.height());

        switch (node.kind) {
            case Kind::Pane:
                for (auto* child : managedChildren(node)) {
                    const float w = prefWidth(*child, toolkit);
                    place(*child, cx + child->number(Prop::LayoutX), cy + child->number(Prop::LayoutY), w, prefHeight(*child, w, toolkit),
                          toolkit);
                }
                break;
            case Kind::StackPane: {
                const auto own = node.pos(Prop::Alignment, {0.5f, 0.5f});
                for (auto* child : managedChildren(node)) {
                    const auto margin = child->insets(Prop::Margin);
                    const float aw = std::max(0.f, cw - margin.width());
                    const float ah = std::max(0.f, ch - margin.height());
                    const float pref = prefWidth(*child, toolkit);
                    const float w = infiniteMax(*child, Prop::MaxWidth) ? aw : std::min(pref, aw);
                    const float prefH = prefHeight(*child, w, toolkit);
                    const float h = infiniteMax(*child, Prop::MaxHeight) ? ah : std::min(prefH, ah);
                    auto align = child->pos(Prop::StackAlignment, own);
                    align.y = std::clamp(align.y, 0.f, 1.f);
                    place(*child, cx + margin.left + (aw - w) * align.x, cy + margin.top + (ah - h) * align.y, w, h, toolkit);
                }
                break;
            }
            case Kind::AnchorPane:
                for (auto* child : managedChildren(node)) {
                    const auto left = child->optionalNumber(Prop::LeftAnchor);
                    const auto right = child->optionalNumber(Prop::RightAnchor);
                    const auto top = child->optionalNumber(Prop::TopAnchor);
                    const auto bottom = child->optionalNumber(Prop::BottomAnchor);
                    const float pref = prefWidth(*child, toolkit);
                    const float w = left && right ? std::max(0.f, cw - *left - *right) : pref;
                    const float h = top && bottom ? std::max(0.f, ch - *top - *bottom) : prefHeight(*child, w, toolkit);
                    const float px = left ? cx + *left : right ? cx + cw - *right - w : cx + child->number(Prop::LayoutX);
                    const float py = top ? cy + *top : bottom ? cy + ch - *bottom - h : cy + child->number(Prop::LayoutY);
                    place(*child, px, py, w, h, toolkit);
                }
                break;
            case Kind::VBox: layoutBox(node, true, cx, cy, cw, ch, toolkit); break;
            case Kind::HBox: layoutBox(node, false, cx, cy, cw, ch, toolkit); break;
            case Kind::TilePane: {
                const auto children = managedChildren(node);
                if (children.empty()) break;
                int perRow = 1;
                const auto [tile, tall] = tilesIn(node, cw, toolkit, perRow);
                const float hgap = node.number(Prop::Hgap);
                const float vgap = node.number(Prop::Vgap);
                for (std::size_t i = 0; i < children.size(); ++i) {
                    const auto column = static_cast<float>(static_cast<int>(i) % perRow);
                    const auto row = static_cast<float>(static_cast<int>(i) / perRow);
                    place(*children[i], cx + column * (tile + hgap), cy + row * (tall + vgap), tile, tall, toolkit);
                }
                break;
            }
            case Kind::ScrollPane: {
                const auto children = managedChildren(node);
                if (children.empty()) break;
                auto& child = *children.front();
                const float h = std::max(ch, prefHeight(child, cw, toolkit));
                node.scroll = std::clamp(node.scroll, 0.f, h - ch);
                place(child, cx, cy - node.scroll, cw, h, toolkit);
                break;
            }
            default: break;
        }
    }
}
