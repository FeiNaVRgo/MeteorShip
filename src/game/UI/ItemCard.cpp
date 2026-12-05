#include "game/UI/ItemCard.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <vector>

#include "game/Components/Pickup.h"
#include "game/Inventory/Turret.h"
#include "engine/UI/Nk.h"

namespace ms::ui {
    namespace {
        constexpr float TitleHeight = 22.f;
        constexpr float LineHeight = 15.f;
        constexpr float StatHeight = 16.f;
        constexpr float RuleHeight = 5.f;
        constexpr float IconSize = 24.f;
        constexpr float IconGap = 3.f;
        constexpr float ScreenMargin = 6.f;
        constexpr float AnchorGap = 10.f;

        const nk_color TitleColor = nk_rgb(255, 214, 120);
        const nk_color KindColor = nk_rgb(140, 160, 185);
        const nk_color TextColor = nk_rgb(205, 210, 220);
        const nk_color LabelColor = nk_rgb(165, 172, 185);
        const nk_color ValueColor = nk_rgb(245, 245, 250);
        const nk_color RuleColor = nk_rgba(120, 130, 150, 140);

        float textWidth(const nk_user_font* font, const std::string_view text) {
            return font->width(font->userdata, font->height, text.data(), static_cast<int>(text.size()));
        }

        // the text broken into lines no wider than `width`, at spaces
        std::vector<std::string> wrap(const nk_user_font* font, const std::string& text, const float width) {
            std::vector<std::string> lines;
            std::string line;
            std::size_t start = 0;
            while (start < text.size()) {
                const auto end = std::min(text.find(' ', start), text.size());
                const std::string word = text.substr(start, end - start);
                const std::string candidate = line.empty() ? word : line + " " + word;
                if (!line.empty() && textWidth(font, candidate) > width) {
                    lines.push_back(line);
                    line = word;
                } else {
                    line = candidate;
                }
                start = end + 1;
            }
            if (!line.empty()) lines.push_back(line);
            return lines;
        }

        // the window's own padding and row spacing, which every row adds to its height
        struct Metrics {
            struct nk_vec2 padding;
            float spacing;
            float border;
        };

        Metrics metricsOf(const nk_context* ctx) {
            return {ctx->style.window.padding, ctx->style.window.spacing.y, ctx->style.window.border};
        }

        // where a card of `size` goes beside `anchor`, kept inside the window
        sf::Vector2f placeBeside(const sf::FloatRect anchor, const sf::Vector2f size, const sf::Vector2u window) {
            const sf::Vector2f screen(window);
            float x = anchor.position.x + anchor.size.x + AnchorGap;
            if (x + size.x > screen.x - ScreenMargin) x = anchor.position.x - AnchorGap - size.x;
            float y = anchor.position.y;
            x = std::clamp(x, ScreenMargin, std::max(ScreenMargin, screen.x - size.x - ScreenMargin));
            y = std::clamp(y, ScreenMargin, std::max(ScreenMargin, screen.y - size.y - ScreenMargin));
            return {x, y};
        }

        // a NO_INPUT window at `bounds`, its body drawn by body(); pulled to the front when asked
        template<typename Body>
        void overlayWindow(nk_context* ctx, const char* name, const struct nk_rect bounds, const nk_color background,
                           const bool bordered, const bool inFront, Body&& body) {
            {
                engine::ui::StyleScope style(ctx);
                style.background(background).color(&ctx->style.window.border_color, nk_rgba(110, 120, 140, 220));
                nk_flags flags = NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR;
                if (bordered) flags |= NK_WINDOW_BORDER;
                nk_window_set_bounds(ctx, name, bounds);
                if (nk_begin(ctx, name, bounds, flags)) body();
                nk_end(ctx);
            }
            if (inFront) nk_window_set_focus(ctx, name);
        }

        void drawIcon(struct nk_command_buffer* canvas, const struct nk_rect rect, const sf::Sprite& icon,
                      const nk_color tint = nk_rgb(255, 255, 255)) {
            const auto image = engine::ui::subImage(icon);
            nk_draw_image(canvas, rect, &image, tint);
        }

        // a slot box with the spell's icon (or an empty box)
        void drawSpellBox(struct nk_command_buffer* canvas, const struct nk_rect box, const inventory::Spell* spell) {
            nk_fill_rect(canvas, box, 2.f, nk_rgba(22, 26, 34, 230));
            nk_stroke_rect(canvas, box, 2.f, 1.f, nk_rgb(80, 88, 100));
            if (spell && spell->getIcon()) {
                drawIcon(canvas, nk_rect(box.x + 2.f, box.y + 2.f, box.w - 4.f, box.h - 4.f), *spell->getIcon());
            }
        }
    }

    void drawItemCard(nk_context* ctx, const sf::Vector2u window, const sf::FloatRect anchor,
                      const ItemCardContent& content, const ItemCardOptions& options) {
        const auto* font = ctx->style.font;
        if (!font) return;
        const auto& info = content.info;
        const auto metrics = metricsOf(ctx);
        const float innerWidth = ItemCardWidth - 2.f * (metrics.padding.x + metrics.border);

        const auto description = info.description.empty() ? std::vector<std::string>{}
                                                           : wrap(font, info.description, innerWidth);
        const auto* spells = content.turret ? &content.turret->getSpells() : nullptr;
        const std::size_t spellCount = spells ? spells->size() : 0;
        const auto perRow = std::max<std::size_t>(
            1, static_cast<std::size_t>((innerWidth + IconGap) / (IconSize + IconGap)));
        const std::size_t iconRows = (spellCount + perRow - 1) / perRow;

        // every row's height, to size the window before it is drawn
        std::vector<float> rows{TitleHeight, LineHeight};
        rows.insert(rows.end(), description.size(), LineHeight);
        rows.push_back(RuleHeight);
        rows.insert(rows.end(), info.stats.size(), StatHeight);
        if (iconRows > 0) {
            rows.push_back(RuleHeight);
            rows.insert(rows.end(), iconRows, IconSize);
        }
        float height = 2.f * (metrics.padding.y + metrics.border) + 4.f;
        for (const float row : rows) height += row + metrics.spacing;

        const sf::Vector2f size{ItemCardWidth, height};
        const auto position = placeBeside(anchor, size, window);
        const struct nk_rect bounds = nk_rect(position.x, position.y, size.x, size.y);

        overlayWindow(ctx, options.windowName, bounds, nk_rgba(12, 16, 24, 238), true, options.inFront, [&] {
            auto* canvas = nk_window_get_canvas(ctx);
            const auto rule = [&] {
                nk_layout_row_dynamic(ctx, RuleHeight, 1);
                struct nk_rect line{};
                nk_widget(&line, ctx);
                const float y = line.y + line.h / 2.f;
                nk_stroke_line(canvas, line.x, y, line.x + line.w, y, 1.f, RuleColor);
            };

            // name, with the icon on the right
            nk_layout_row_dynamic(ctx, TitleHeight, 1);
            struct nk_rect title{};
            nk_widget(&title, ctx);
            float textRight = title.x + title.w;
            if (content.icon) {
                drawIcon(canvas, nk_rect(title.x + title.w - TitleHeight, title.y, TitleHeight, TitleHeight),
                         *content.icon);
                textRight -= TitleHeight + 4.f;
            }
            nk_draw_text(canvas, nk_rect(title.x, title.y + (TitleHeight - font->height) / 2.f,
                                         textRight - title.x, font->height),
                         info.name.c_str(), static_cast<int>(info.name.size()), font, nk_rgba(0, 0, 0, 0),
                         TitleColor);

            nk_layout_row_dynamic(ctx, LineHeight, 1);
            nk_label_colored(ctx, info.kind.c_str(), NK_TEXT_LEFT, KindColor);
            for (const auto& line : description) nk_label_colored(ctx, line.c_str(), NK_TEXT_LEFT, TextColor);
            rule();

            constexpr float columns[] = {0.58f, 0.42f};
            nk_layout_row(ctx, NK_DYNAMIC, StatHeight, 2, columns);
            for (const auto& [label, value] : info.stats) {
                nk_label_colored(ctx, label.c_str(), NK_TEXT_LEFT, LabelColor);
                nk_label_colored(ctx, value.c_str(), NK_TEXT_RIGHT, ValueColor);
            }

            // a turret's spells, in deck order, empty slots too
            if (iconRows > 0) {
                rule();
                for (std::size_t row = 0; row < iconRows; ++row) {
                    nk_layout_row_dynamic(ctx, IconSize, 1);
                    struct nk_rect strip{};
                    nk_widget(&strip, ctx);
                    for (std::size_t column = 0; column < perRow; ++column) {
                        const std::size_t index = row * perRow + column;
                        if (index >= spellCount) break;
                        const auto box = nk_rect(strip.x + static_cast<float>(column) * (IconSize + IconGap), strip.y,
                                                 IconSize, IconSize);
                        const auto& slot = (*spells)[index];
                        drawSpellBox(canvas, box, slot ? &*slot : nullptr);
                    }
                }
            }
        });
    }

    void drawPrompt(nk_context* ctx, const char* windowName, const sf::Vector2u window, const sf::Vector2f point,
                    const std::string& text, const nk_color color) {
        const auto* font = ctx->style.font;
        if (!font) return;
        const auto metrics = metricsOf(ctx);
        const float width = textWidth(font, text) + 2.f * (metrics.padding.x + metrics.border) + 12.f;
        const float height = font->height + 2.f * (metrics.padding.y + metrics.border) + metrics.spacing + 6.f;
        const sf::Vector2f screen(window);
        const float x = std::clamp(point.x - width / 2.f, ScreenMargin, std::max(ScreenMargin, screen.x - width - ScreenMargin));
        const float y = std::clamp(point.y - height, ScreenMargin, std::max(ScreenMargin, screen.y - height - ScreenMargin));
        overlayWindow(ctx, windowName, nk_rect(x, y, width, height), nk_rgba(12, 16, 24, 215), true, false, [&] {
            nk_layout_row_dynamic(ctx, font->height + 2.f, 1);
            nk_label_colored(ctx, text.c_str(), NK_TEXT_CENTERED, color);
        });
    }

    void drawPickupPrompt(nk_context* ctx, const sf::Vector2u window, const sf::Vector2f center,
                          const components::Pickup& pickup, const bool room) {
        const std::string label = pickup.label.empty() ? "it" : pickup.label;
        // above the item
        constexpr float itemHalfSize = 18.f;
        drawPrompt(ctx, "PickupPrompt", window, center - sf::Vector2f{0.f, itemHalfSize + 4.f},
                   room ? "Press E to pick up " + label : "No room for " + label + " - throw something out",
                   room ? nk_rgb(255, 230, 140) : nk_rgb(240, 110, 100));

        // and its card beside it, as when hovering it in the inventory
        const sf::FloatRect anchor{center - sf::Vector2f{itemHalfSize, itemHalfSize}, {2.f * itemHalfSize, 2.f * itemHalfSize}};
        const ItemCardOptions options{.windowName = "PickupCard"};
        if (pickup.spell) {
            drawItemCard(ctx, window, anchor, {.info = inventory::describe(*pickup.spell), .icon = pickup.spell->getIcon()},
                         options);
        } else if (pickup.turret) {
            drawItemCard(ctx, window, anchor,
                         {.info = inventory::describe(*pickup.turret), .icon = pickup.turret->getIcon(),
                          .turret = pickup.turret.get()},
                         options);
        }
    }

    void drawDraggedIcon(nk_context* ctx, const char* windowName, const sf::Vector2f center, const float size,
                         const sf::Sprite* icon, const std::string& fallbackText) {
        // the window's padding is outside the icon, so nothing gets clipped
        const auto metrics = metricsOf(ctx);
        const float pad = metrics.padding.x + metrics.border + 2.f;
        const struct nk_rect bounds = nk_rect(center.x - size / 2.f - pad, center.y - size / 2.f - pad,
                                              size + 2.f * pad, size + 2.f * pad);
        overlayWindow(ctx, windowName, bounds, nk_rgba(0, 0, 0, 0), false, true, [&] {
            auto* canvas = nk_window_get_canvas(ctx);
            const auto box = nk_rect(center.x - size / 2.f, center.y - size / 2.f, size, size);
            nk_fill_rect(canvas, box, 3.f, nk_rgba(22, 26, 34, 170));
            nk_stroke_rect(canvas, box, 3.f, 2.f, nk_rgb(255, 215, 0));
            if (icon) {
                drawIcon(canvas, nk_rect(box.x + 4.f, box.y + 4.f, box.w - 8.f, box.h - 8.f), *icon,
                         nk_rgba(255, 255, 255, 230));
            } else if (const auto* font = ctx->style.font) {
                nk_draw_text(canvas, nk_rect(box.x + 3.f, box.y + 3.f, box.w - 6.f, box.h - 6.f), fallbackText.c_str(),
                             static_cast<int>(fallbackText.size()), font, nk_rgba(0, 0, 0, 0), nk_rgb(255, 255, 255));
            }
        });
    }
}
