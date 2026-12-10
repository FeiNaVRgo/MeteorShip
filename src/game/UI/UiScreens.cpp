#include "game/UI/Ui.h"

#include <algorithm>
#include <cmath>
#include <format>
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

        // ---- a layer: texts placed on the whole window ----

        void layer(const Node& node, const std::string& window) {
            if (ui.beginLayer(window.c_str(), node.background)) {
                for (const auto& child : node.children) {
                    if (shown(child)) placedText(child);
                }
            }
            nk_end(ctx);
        }

        // at the window's anchor point plus (x, y), y being the baseline; align says which
        // end of the text (or its middle) is there
        void placedText(const Node& node) {
            const auto size = ui.windowSize();
            const auto& face = font(node.font);
            const auto words = scope.text(node.text);
            float x = size.x * node.anchor.x + node.x;
            if (node.align != layout::Align::Left) {
                const float width = face.width(words);
                x = node.align == layout::Align::Center ? x - width / 2.f : x - width;
            }
            x = std::round(x);
            const float baseline = std::round(size.y * node.anchor.y + node.y);
            if (node.halo) draw::haloText(ui.canvas(), face, x, baseline, words, node.color);
            else draw::text(ui.canvas(), face, x, baseline, words, node.color);
        }

        // ---- a panel: a box of rows ----

        void panel(const Node& node, const std::string& window) {
            const auto size = ui.windowSize();
            const auto& style = ctx->style.window;
            // never bigger than the window, with a little of it showing around
            const float width = std::min(node.width, size.x - 16.f);
            const float height = std::min(node.height ? *node.height : screen::panelHeight(node, scope, style.padding.y, style.spacing.y),
                                          size.y - 16.f);
            const float x = std::round(size.x * node.anchor.x + node.x - width * node.pivot.x);
            const float y = std::round(size.y * node.anchor.y + node.y - height * node.pivot.y);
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
                    case Kind::Spacer: ui.spacer(node.height.value_or(layout::usualHeight(node))); break;
                    default:
                        // a cell on its own: a row of one
                        nk_layout_row_dynamic(ctx, node.height.value_or(layout::usualHeight(node)), 1);
                        cell(node);
                        break;
                }
            }
        }

        void row(const Node& node) {
            const float height = node.height.value_or(layout::usualHeight(node));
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
            const auto& face = font(node.font);
            const auto words = scope.text(node.text);
            if (!node.halo) {
                draw::textIn(ui.canvas(), face, place.rect, words, node.color, align(node.align));
                return;
            }
            float x = place.rect.x;
            if (node.align != layout::Align::Left) {
                const float width = face.width(words);
                x = node.align == layout::Align::Center ? place.rect.x + (place.rect.w - width) / 2.f
                                                        : place.rect.x + place.rect.w - width;
            }
            draw::haloText(ui.canvas(), face, x, draw::baselineIn(face, place.rect), words, node.color);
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
