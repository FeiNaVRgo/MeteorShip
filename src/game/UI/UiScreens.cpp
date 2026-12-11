#include "game/UI/Ui.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <string>
#include <vector>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "engine/UI/Nk.h"
#include "game/UI/Layout.h"
#include "game/UI/ScreenData.h"
#include "game/UI/ScreenEvent.h"
#include "game/UI/ScreenLibrary.h"

// Screens made of an XML layout and a Lua script (UI_SCREENS.md): the layout drawn with
// Ui's own building blocks, so they look exactly like the screens written in C++.

namespace ms::ui {
    using layout::Kind;
    using layout::Node;

    struct ScreenPainter {
        Ui& ui;
        nk_context* ctx;
        std::string_view name;
        screen::Scope& scope;
        std::vector<ScreenEvent>& events;

        [[nodiscard]] const draw::Font& font(const layout::Font font) const {
            switch (font) {
                case layout::Font::Body: return ui.fonts.body;
                case layout::Font::Small: return ui.fonts.small;
                case layout::Font::Label: return ui.fonts.label;
                case layout::Font::LabelBold: return ui.fonts.labelBold;
                case layout::Font::Number: return ui.fonts.number;
                case layout::Font::NumberLarge: return ui.fonts.numberLarge;
                case layout::Font::Title: return ui.fonts.title;
                case layout::Font::Mono: return ui.fonts.mono;
            }
            return ui.fonts.body;
        }

        static draw::Align align(const layout::Align align) {
            switch (align) {
                case layout::Align::Left: return draw::Align::Left;
                case layout::Align::Center: return draw::Align::Center;
                case layout::Align::Right: return draw::Align::Right;
            }
            return draw::Align::Left;
        }

        static Ui::ButtonStyle style(const layout::ButtonStyle style) {
            switch (style) {
                case layout::ButtonStyle::Primary: return Ui::ButtonStyle::Primary;
                case layout::ButtonStyle::Secondary: return Ui::ButtonStyle::Secondary;
                case layout::ButtonStyle::Danger: return Ui::ButtonStyle::Danger;
                case layout::ButtonStyle::Tab: return Ui::ButtonStyle::Tab;
                case layout::ButtonStyle::TabActive: return Ui::ButtonStyle::TabActive;
            }
            return Ui::ButtonStyle::Primary;
        }

        static Ui::Look look(const layout::Look look) {
            switch (look) {
                case layout::Look::Glass: return Ui::Look::Glass;
                case layout::Look::Solid: return Ui::Look::Solid;
                case layout::Look::None: return Ui::Look::None;
            }
            return Ui::Look::Glass;
        }

        [[nodiscard]] bool shown(const Node& node) const { return !node.condition || scope.truthy(*node.condition); }

        [[nodiscard]] float number(const layout::Number& number) const { return scope.number(number); }
        [[nodiscard]] float size(const std::optional<layout::Number>& size) const { return size ? scope.number(*size) : 0.f; }
        // a row's or cell's height in a panel
        [[nodiscard]] float rowHeight(const Node& node) const {
            return node.height ? scope.number(*node.height) : layout::usualHeight(node);
        }

        void draw(const layout::Screen& screen) {
            for (std::size_t index = 0; index < screen.nodes.size(); ++index) {
                const auto& node = screen.nodes[index];
                if (!shown(node)) continue;
                // Nuklear keeps a window's state (an open combo) by its name
                const auto window = std::format("{}#{}", name, index);
                if (node.kind == Kind::Layer) layer(node, window);
                else panel(node, window);
            }
        }

        // ---- a layer: elements placed on the whole window ----

        void layer(const Node& node, const std::string& window) {
            if (ui.beginLayer(window.c_str(), node.background)) {
                const auto size = ui.windowSize();
                const auto whole = nk_rect(0.f, 0.f, size.x, size.y);
                for (const auto& child : node.children) {
                    if (shown(child)) placed(child, whole);
                }
            }
            nk_end(ctx);
        }

        // the point of `parent` the element hangs from, moved by its x and y
        [[nodiscard]] struct nk_vec2 pointIn(const Node& node, const struct nk_rect parent) const {
            return nk_vec2(parent.x + parent.w * node.anchor.x + number(node.x), parent.y + parent.h * node.anchor.y + number(node.y));
        }

        // its box: its pivot at its point
        [[nodiscard]] struct nk_rect boxIn(const Node& node, const struct nk_rect parent) const {
            const auto point = pointIn(node, parent);
            const float width = size(node.width);
            const float height = size(node.height);
            return nk_rect(point.x - width * node.pivot.x, point.y - height * node.pivot.y, width, height);
        }

        // `node` placed in `parent` (a box, or the window); `stacked`: a row stack put it at
        // parent's top-left corner, so a text or keycap starts there whatever its alignment
        void placed(const Node& node, const struct nk_rect parent, const bool stacked = false) {
            auto* paint = ui.canvas();
            switch (node.kind) {
                case Kind::Box: {
                    const auto box = boxIn(node, parent);
                    draw::rect(paint, box, scope.color(node.fill));
                    for (const auto& child : node.children) {
                        if (shown(child)) placed(child, box);
                    }
                    return;
                }
                case Kind::Rect: draw::rect(paint, boxIn(node, parent), scope.color(node.color)); return;
                case Kind::Frame:
                    draw::frame(paint, boxIn(node, parent), scope.color(node.color), scope.color(node.fill), node.corner, node.thickness);
                    return;
                case Kind::Dashed: draw::dashed(paint, boxIn(node, parent), scope.color(node.color), node.thickness); return;
                case Kind::Sprite: {
                    const auto handle = static_cast<int>(std::lround(scope.number(*node.image, 0.0)));
                    if (handle >= 1 && static_cast<std::size_t>(handle) <= ui.screenSprites.size()) {
                        if (const auto* picture = ui.screenSprites[static_cast<std::size_t>(handle) - 1]) {
                            draw::sprite(paint, boxIn(node, parent), *picture, scope.color(node.color));
                        }
                    }
                    return;
                }
                case Kind::Bar: bar(node, boxIn(node, parent)); return;
                case Kind::Keycap: {
                    const auto point = pointIn(node, parent);
                    const auto& face = font(node.font);
                    const auto words = scope.text(node.text);
                    const float width = keycapWidth(face, words);
                    float x = point.x;
                    if (!stacked && node.align == layout::Align::Center) x -= width / 2.f;
                    else if (!stacked && node.align == layout::Align::Right) x -= width;
                    (void)draw::keycap(paint, face, x, point.y, words, scope.color(node.fill), scope.color(node.color));
                    return;
                }
                case Kind::Text: placedText(node, parent, stacked); return;
                case Kind::Stack: stack(node, pointIn(node, parent)); return;
                case Kind::List: {
                    // each item's elements in the same box as the list, moved by x/y and dx/dy per item
                    if (!node.bind) return;
                    int index = 0;
                    screen::forEachRow(scope, *node.bind, [&] {
                        const auto moved = nk_rect(parent.x + number(node.x) + node.dx * static_cast<float>(index),
                                                   parent.y + number(node.y) + node.dy * static_cast<float>(index), parent.w, parent.h);
                        for (const auto& child : node.children) {
                            if (shown(child)) placed(child, moved);
                        }
                        ++index;
                    });
                    return;
                }
                default: return;
            }
        }

        static float keycapWidth(const draw::Font& face, const std::string_view words) {
            return std::round(face.width(words) + 10.f); // draw::keycap's
        }

        void bar(const Node& node, const struct nk_rect box) {
            auto* paint = ui.canvas();
            const auto fraction = static_cast<float>(scope.number(*node.value, 0.0));
            const auto on = scope.color(node.color);
            const auto off = scope.color(node.off);
            switch (node.bar) {
                case layout::BarStyle::Ticks: draw::ticks(paint, box, fraction, on, off); return;
                case layout::BarStyle::Cells: draw::cells(paint, box, fraction, node.count, on, off); return;
                case layout::BarStyle::Fill:
                    draw::rect(paint, box, off);
                    draw::rect(paint, nk_rect(box.x, box.y, std::round(box.w * std::clamp(fraction, 0.f, 1.f)), box.h), on);
                    return;
            }
        }

        // a text with a width is laid out in its box like a panel's; without one it sits at
        // its point, y being its baseline and align saying which end (or its middle) is there
        void placedText(const Node& node, const struct nk_rect parent, const bool stacked) {
            auto* paint = ui.canvas();
            const auto& face = font(node.font);
            const auto words = scope.text(node.text);
            const auto color = scope.color(node.color);
            const bool halo = scope.flag(node.halo);
            if (node.width) {
                const auto box = boxIn(node, parent);
                if (node.back) draw::rect(paint, box, scope.color(*node.back));
                textIn(face, box, words, color, halo, node.align);
                return;
            }
            const auto point = pointIn(node, parent);
            const auto align = stacked ? layout::Align::Left : node.align;
            // measured only when something needs it (a left-aligned text doesn't)
            const float width = node.back || align != layout::Align::Left ? face.width(words) : 0.f;
            if (node.back) {
                // on a strip 8 pixels wider each side, as tall as its capitals and 6 more each way
                const float center = align == layout::Align::Center ? point.x
                                   : align == layout::Align::Left   ? point.x + width / 2.f
                                                                    : point.x - width / 2.f;
                const auto strip = nk_rect(std::round(center - width / 2.f - 8.f), point.y - face.cap - 6.f, std::round(width + 16.f),
                                           face.cap + 12.f);
                draw::rect(paint, strip, scope.color(*node.back));
                textIn(face, strip, words, color, halo, layout::Align::Center);
                return;
            }
            float x = point.x;
            if (align == layout::Align::Center) x -= width / 2.f;
            else if (align == layout::Align::Right) x -= width;
            if (halo) draw::haloText(paint, face, x, point.y, words, color);
            else draw::text(paint, face, x, point.y, words, color);
        }

        void textIn(const draw::Font& face, const struct nk_rect box, const std::string_view words, const nk_color color, const bool halo,
                    const layout::Align alignment) {
            if (!halo) {
                draw::textIn(ui.canvas(), face, box, words, color, align(alignment));
                return;
            }
            float x = box.x;
            if (alignment != layout::Align::Left) {
                const float width = face.width(words);
                x = alignment == layout::Align::Center ? box.x + (box.w - width) / 2.f : box.x + box.w - width;
            }
            draw::haloText(ui.canvas(), face, x, draw::baselineIn(face, box), words, color);
        }

        // ---- stacks: one element after another ----

        // `each` for every element of a stack, with the rows of its lists entered
        void eachStacked(const std::vector<Node>& nodes, const std::function<void(const Node&)>& each) {
            for (const auto& node : nodes) {
                if (!shown(node)) continue;
                if (node.kind == Kind::List) {
                    if (node.bind) screen::forEachRow(scope, *node.bind, [&] { eachStacked(node.children, each); });
                } else {
                    each(node);
                }
            }
        }

        // how wide an element is in a row stack
        float widthOf(const Node& node) {
            switch (node.kind) {
                case Kind::Text: return node.width ? size(node.width) : font(node.font).width(scope.text(node.text));
                case Kind::Keycap: return keycapWidth(font(node.font), scope.text(node.text));
                case Kind::Stack: {
                    if (node.direction != layout::Direction::Row) return 0.f;
                    std::vector<float> widths, gaps;
                    measure(node, widths, gaps);
                    float total = 0.f;
                    for (std::size_t i = 0; i < widths.size(); ++i) total += widths[i] + (i + 1 < widths.size() ? gaps[i] : 0.f);
                    return total;
                }
                default: return size(node.width);
            }
        }

        void measure(const Node& stack, std::vector<float>& widths, std::vector<float>& gaps) {
            eachStacked(stack.children, [&](const Node& node) {
                widths.push_back(widthOf(node));
                gaps.push_back(node.gap.value_or(stack.spacing));
            });
        }

        void stack(const Node& node, const struct nk_vec2 point) {
            if (node.direction == layout::Direction::Column) {
                // down from the point: each element where the one before ended, plus its gap
                float top = point.y;
                eachStacked(node.children, [&](const Node& child) {
                    // across, its own alignment counts (a centred text is centred on the stack's x)
                    placed(child, nk_rect(point.x, top, 0.f, 0.f));
                    top += size(child.height) + child.gap.value_or(node.spacing);
                });
                return;
            }
            std::vector<float> widths, gaps;
            measure(node, widths, gaps);
            const auto positions = screen::rowPositions(widths, gaps, node.align, point.x);
            std::size_t index = 0;
            eachStacked(node.children, [&](const Node& child) {
                if (index < positions.size()) placed(child, nk_rect(positions[index], point.y, 0.f, 0.f), true);
                ++index;
            });
        }

        // ---- a panel: a box of rows ----

        void panel(const Node& node, const std::string& window) {
            const auto size = ui.windowSize();
            const auto& style = ctx->style.window;
            // never bigger than the window, with a little of it showing around
            const float width = std::min(this->size(node.width), size.x - 16.f);
            const float height = std::min(node.height ? scope.number(*node.height) : screen::panelHeight(node, scope, style.padding.y, style.spacing.y),
                                          size.y - 16.f);
            const float x = std::round(size.x * node.anchor.x + number(node.x) - width * node.pivot.x);
            const float y = std::round(size.y * node.anchor.y + number(node.y) - height * node.pivot.y);
            if (ui.beginPanel(window.c_str(), nk_rect(x, y, width, height), look(node.look))) rows(node.children);
            ui.endPanel();
        }

        void rows(const std::vector<Node>& nodes) {
            for (const auto& node : nodes) {
                if (!shown(node)) continue;
                switch (node.kind) {
                    case Kind::Row: row(node); break;
                    case Kind::List:
                        if (node.bind) screen::forEachRow(scope, *node.bind, [&] { rows(node.children); });
                        break;
                    case Kind::Rule: ui.rule(); break;
                    case Kind::Spacer: ui.spacer(rowHeight(node)); break;
                    default:
                        // a cell on its own: a row of one
                        nk_layout_row_dynamic(ctx, rowHeight(node), 1);
                        cell(node);
                        break;
                }
            }
        }

        void row(const Node& node) {
            const float height = rowHeight(node);
            std::vector<const Node*> cells;
            int count = 0;
            for (const auto& child : node.children) {
                if (!shown(child)) continue;
                cells.push_back(&child);
                count += child.kind == Kind::Skip ? child.count : 1;
            }
            const bool shares = std::ranges::all_of(node.columns, [](const float width) { return width <= 0.f; });
            if (node.columns.empty()) {
                // as many equal columns as it has cells
                nk_layout_row_dynamic(ctx, height, std::max(count, 1));
            } else if (shares) {
                nk_layout_row_dynamic(ctx, height, static_cast<int>(node.columns.size()));
            } else {
                nk_layout_row_template_begin(ctx, height);
                for (const float width : node.columns) {
                    if (width > 0.f) nk_layout_row_template_push_static(ctx, width);
                    else nk_layout_row_template_push_dynamic(ctx);
                }
                nk_layout_row_template_end(ctx);
            }
            for (const auto* child : cells) cell(*child);
        }

        void cell(const Node& node) {
            switch (node.kind) {
                case Kind::Skip: ui.skip(node.count); return;
                case Kind::Text: text(node); return;
                case Kind::Button: {
                    const bool enabled = !node.enabled || scope.truthy(*node.enabled);
                    if (ui.button(scope.text(node.text), style(node.style), enabled)) send(node, sol::object{});
                    return;
                }
                case Kind::Slider: {
                    auto value = static_cast<float>(scope.number(*node.value));
                    if (nk_slider_float(ctx, scope.number(node.min), &value, scope.number(node.max), scope.number(node.step))) {
                        send(node, sol::make_object(scope.state(), static_cast<double>(value)));
                    }
                    return;
                }
                case Kind::Checkbox: {
                    nk_bool on = scope.truthy(*node.value) ? nk_true : nk_false;
                    if (nk_checkbox_label(ctx, "", &on)) send(node, sol::make_object(scope.state(), on != nk_false));
                    return;
                }
                case Kind::Combo: combo(node); return;
                default: ui.skip(); return;
            }
        }

        void text(const Node& node) {
            const auto place = ui.cell();
            if (!place.valid) return;
            textIn(font(node.font), place.rect, scope.text(node.text), scope.color(node.color), scope.flag(node.halo), node.align);
        }

        void combo(const Node& node) {
            const auto options = scope.texts(*node.options);
            if (options.empty()) {
                ui.skip();
                return;
            }
            std::vector<const char*> items;
            items.reserve(options.size());
            for (const auto& option : options) items.push_back(option.c_str());
            const int last = static_cast<int>(items.size()) - 1;
            // the option's number from 1 in the data, from 0 in Nuklear
            const int selected = std::clamp(static_cast<int>(std::lround(scope.number(*node.value, 1.0))) - 1, 0, last);
            // the list that opens is a popup: it needs a background of its own
            engine::ui::StyleScope popup(ctx);
            popup.item(&ctx->style.window.fixed_background, nk_style_item_color(draw::PanelFill));
            const int now = std::clamp(nk_combo(ctx, items.data(), last + 1, selected, static_cast<int>(node.itemHeight),
                                                nk_vec2(node.popupWidth, node.popupHeight)),
                                       0, last);
            if (now != selected) send(node, sol::make_object(scope.state(), now + 1));
        }

        void send(const Node& node, sol::object value) {
            lua_State* lua = scope.state();
            ScreenEvent event{.action = node.action, .value = std::move(value), .row = {}, .arg = {}};
            if (const int row = scope.row()) event.row = sol::object(lua, row);
            if (node.arg) {
                if (const auto* path = node.arg->single()) {
                    scope.push(*path);
                    event.arg = sol::object(lua, -1);
                    lua_pop(lua, 1);
                } else {
                    event.arg = sol::make_object(lua, scope.text(*node.arg));
                }
            }
            events.push_back(std::move(event));
        }
    };

    void Ui::screen(const std::string_view name, const sol::table& data, std::vector<ScreenEvent>& events) {
        const auto* layout = screens->find(name);
        if (!layout || !data.valid()) {
            // shown, so a broken file can't go unnoticed (what is wrong is in the console)
            if (beginLayer("ScreenMissing", false)) {
                const auto size = windowSize();
                const auto line = std::format("UI SCREEN {} COULD NOT BE READ  ·  F12", name);
                draw::text(canvas(), fonts.label, std::round((size.x - fonts.label.width(line)) / 2.f), std::round(size.y / 2.f),
                           line, draw::Worse);
            }
            nk_end(ctx);
            return;
        }
        lua_State* lua = data.lua_state();
        const int top = lua_gettop(lua);
        data.push();
        screen::Scope scope(lua, lua_gettop(lua));
        ScreenPainter{*this, ctx, name, scope, events}.draw(*layout);
        lua_settop(lua, top);
    }

    const layout::Screen* Ui::findScreen(const std::string_view name) { return screens->find(name); }

    std::uint64_t Ui::screensVersion() const { return screens->version(); }

    void Ui::reloadScreens() { screens->reloadAll(); }
}
