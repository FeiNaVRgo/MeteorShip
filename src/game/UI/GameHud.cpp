#include "game/UI/GameHud.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <string>
#include <utility>

#include "engine/UI/Nk.h"

namespace ms::ui {
    namespace {
        // bottom centre, above the inventory's status line; the abilities sit just above it
        constexpr float StatusGap = 40.f;
        constexpr sf::Vector2f StatusSize{300.f, 74.f};
        constexpr float AbilityRowHeight = 18.f;
        const engine::ui::Panel<engine::ui::place::BottomCenter> statusPanel{
            .name = "HUD", .size = StatusSize, .placement = {.gap = StatusGap}, .style = engine::ui::PanelStyle::overlay(110)};

        // the menu stays above the full-screen inventory window, so it gets the clicks
        const engine::ui::Panel<engine::ui::place::Center, engine::ui::focus::Always> pausePanel{
            .name = "RunMenu", .size = {260.f, 220.f}, .style = engine::ui::PanelStyle::dialog()};
        const engine::ui::Panel<engine::ui::place::Center, engine::ui::focus::Always> gameOverPanel{
            .name = "RunMenu", .size = {260.f, 290.f}, .style = engine::ui::PanelStyle::dialog()};

        // right edge, clear of the inventory on the left; brought to the front while
        // the mouse is over it, so its buttons get the clicks
        const engine::ui::Panel<engine::ui::place::RightCenter, engine::ui::focus::OnHover> shopPanel{
            .name = "Shop", .size = {320.f, 330.f}, .placement = {.margin = 16.f}, .style = engine::ui::PanelStyle::dialog()};

        nk_color hullColor(const float fraction) {
            if (fraction > 0.5f) return nk_rgb(70, 200, 90);
            if (fraction > 0.25f) return nk_rgb(230, 190, 60);
            return nk_rgb(220, 60, 60);
        }

        std::string waveText(const scene_logic::WaveDirector& waves, const bool shopOpen) {
            if (waves.empty()) return "No waves";
            if (shopOpen) return "Shop open";
            if (waves.betweenWaves()) {
                return std::format("Wave {} in {:.0f}s", waves.waveNumber() + 1, std::ceil(waves.pauseRemaining()));
            }
            return std::format("Wave {}", waves.waveNumber());
        }
    }

    std::string formatTime(const float seconds) {
        const int total = static_cast<int>(seconds);
        return std::format("{}:{:02}", total / 60, total % 60);
    }

    void GameHud::drawStatus(nk_context* ctx, const sf::Vector2u window, const StatusView& view) const {
        nk_size current = 0;
        nk_size maximum = 1;
        if (view.hull.present) {
            current = static_cast<nk_size>(std::ceil(view.hull.current));
            maximum = std::max<nk_size>(1, static_cast<nk_size>(std::ceil(view.hull.max)));
        }

        engine::ui::StyleScope barColor(ctx);
        barColor.item(&ctx->style.progress.cursor_normal, nk_style_item_color(hullColor(view.hull.fraction())));
        statusPanel.draw(ctx, window, [&] {
            engine::ui::weightedRow(ctx, 18.f, {0.2f, 0.55f, 0.25f},
                        [&] { nk_label(ctx, "HULL", NK_TEXT_LEFT); },
                        [&] { nk_prog(ctx, current, maximum, nk_false); },
                        [&] { nk_label(ctx, std::format("{}/{}", current, maximum).c_str(), NK_TEXT_RIGHT); });
            engine::ui::labelRow(ctx, 18.f, {{std::format("Score {}", view.stats.score)},
                                 {std::format("Kills {}", view.stats.kills), NK_TEXT_CENTERED},
                                 {std::format("Best {}", view.bestScore), NK_TEXT_RIGHT}});
            engine::ui::labelRow(ctx, 18.f, {{waveText(view.waves, view.shopOpen)},
                                 {std::format("Scrap {}", view.scrap), NK_TEXT_CENTERED},
                                 {formatTime(view.stats.timeSurvived), NK_TEXT_RIGHT}});
        });
    }

    void GameHud::drawAbilities(nk_context* ctx, const sf::Vector2u window,
                                const std::span<const AbilityReading> abilities) const {
        if (abilities.empty()) return;
        const auto& style = ctx->style.window;
        const float height = static_cast<float>(abilities.size()) * (AbilityRowHeight + style.spacing.y) +
                             style.padding.y * 2.f + 4.f;
        const engine::ui::Panel<engine::ui::place::BottomCenter> panel{
            .name = "Abilities", .size = {StatusSize.x, height}, .placement = {.gap = StatusGap + StatusSize.y + 6.f},
            .style = engine::ui::PanelStyle::overlay(110)};
        engine::ui::StyleScope barColor(ctx);
        barColor.item(&ctx->style.progress.cursor_normal, nk_style_item_color(nk_rgb(110, 170, 255)));
        panel.draw(ctx, window, [&] {
            for (const auto& ability : abilities) {
                const std::string name = ability.key.empty() ? ability.name : std::format("[{}] {}", ability.key, ability.name);
                engine::ui::weightedRow(ctx, AbilityRowHeight, {0.55f, 0.45f},
                    [&] { nk_label(ctx, name.c_str(), NK_TEXT_LEFT); },
                    [&] {
                        if (ability.active > 0.f) {
                            nk_label_colored(ctx, std::format("ACTIVE {:.1f}s", ability.active).c_str(), NK_TEXT_RIGHT,
                                             nk_rgb(255, 210, 90));
                        } else if (ability.remaining > 0.f) {
                            nk_prog(ctx, static_cast<nk_size>(ability.readiness * 100.f), 100, nk_false);
                        } else {
                            nk_label_colored(ctx, "READY", NK_TEXT_RIGHT, nk_rgb(110, 220, 120));
                        }
                    });
            }
        });
    }

    void GameHud::drawNews(nk_context* ctx, const sf::Vector2u window, const std::span<const std::string> lines) const {
        if (lines.empty()) return;
        constexpr float LineHeight = 22.f;
        const auto& style = ctx->style.window;
        const float height = static_cast<float>(lines.size()) * (LineHeight + style.spacing.y) + style.padding.y * 2.f + 4.f;
        const engine::ui::Panel<engine::ui::place::TopCenter> panel{
            .name = "News", .size = {420.f, height}, .placement = {.gap = 70.f}, .style = engine::ui::PanelStyle::overlay(170)};
        panel.draw(ctx, window, [&] {
            nk_layout_row_dynamic(ctx, LineHeight, 1);
            for (const auto& line : lines) nk_label_colored(ctx, line.c_str(), NK_TEXT_CENTERED, nk_rgb(255, 215, 110));
        });
    }

    void GameHud::drawDebug(nk_context* ctx, const sf::Vector2u window, const DebugView& view) const {
        std::vector<std::string> lines{
            std::format("Frame  {:.2f} ms ({:.0f} fps)", view.frame * 1000.f, view.frame > 0.f ? 1.f / view.frame : 0.f),
            std::format("Step   {:.2f} ms", view.step * 1000.f),
        };
        for (const auto& [name, seconds] : view.slowestSystems) {
            lines.push_back(std::format("  {:<13}{:.2f} ms", name, seconds * 1000.f));
        }
        for (const auto& [label, value] : view.reports) lines.push_back(std::format("{:<12}{}", label, value));
        lines.insert(lines.end(), {
            std::format("Entities    {}", view.entities),
            std::format("Enemies     {}", view.enemies),
            std::format("Projectiles {}", view.projectiles),
            std::format("Chunks      {} active, {} loaded", view.activeChunks, view.loadedChunks),
            std::format("            {} queued, {} saved", view.queuedChunks, view.savedChunks),
            std::format("Stored      {} whole, {} recipes", view.storedEntities, view.storedRecipes),
            std::format("            {} KB+", (view.storedBytes + 1023) / 1024),
            std::format("Chunk size  {:.0f} px, {} groups", view.chunkSize, view.chunkGroups),
            std::format("Sectors     {}, {} structures", view.sectors, view.structures),
            std::format("Quadtrees   {} nodes", view.quadtreeNodes),
            std::format("Errors      {}", view.errors),
        });
        constexpr float lineHeight = 16.f;
        // each row also takes the window's row spacing, plus padding above and below
        const auto& style = ctx->style.window;
        const float height = static_cast<float>(lines.size()) * (lineHeight + style.spacing.y) +
                             style.padding.y * 2.f + 4.f;
        const engine::ui::Panel<engine::ui::place::At> panel{.name = "DebugOverlay", .size = {230.f, height},
                                     .placement = {.position = {12.f, 150.f}}, .style = engine::ui::PanelStyle::overlay(150)};
        panel.draw(ctx, window, [&] {
            nk_layout_row_dynamic(ctx, lineHeight, 1);
            for (const auto& line : lines) nk_label(ctx, line.c_str(), NK_TEXT_LEFT);
        });
    }

    void GameHud::drawChunkLabels(nk_context* ctx, const sf::Vector2u window,
                                  const std::span<const ChunkLabel> labels) const {
        if (labels.empty()) return;
        // one see-through window over the whole screen that takes no input and stays at
        // the back, so the tags never cover the inventory or take its clicks
        constexpr const char* name = "ChunkLabels";
        const struct nk_rect area = nk_rect(0.f, 0.f, static_cast<float>(window.x), static_cast<float>(window.y));
        {
            engine::ui::StyleScope style(ctx);
            style.background(nk_rgba(0, 0, 0, 0));
            nk_window_set_bounds(ctx, name, area);
            if (nk_begin(ctx, name, area, NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND)) {
                auto* canvas = nk_window_get_canvas(ctx);
                const auto* font = ctx->style.font;
                for (const auto& [position, text] : labels) {
                    const int length = static_cast<int>(text.size());
                    const float width = font->width(font->userdata, font->height, text.c_str(), length);
                    nk_fill_rect(canvas, nk_rect(position.x, position.y, width + 8.f, font->height + 4.f), 2.f,
                                 nk_rgba(0, 0, 0, 150));
                    nk_draw_text(canvas, nk_rect(position.x + 4.f, position.y + 2.f, width, font->height),
                                 text.c_str(), length, font, nk_rgba(0, 0, 0, 0), nk_rgb(110, 220, 255));
                }
            }
            nk_end(ctx);
        }
    }

    void GameHud::drawChunkMap(nk_context* ctx, const sf::Vector2u window, const ChunkMapView& view) const {
        if (view.columns <= 0 || view.rows <= 0) return;
        constexpr float Cell = 9.f;
        constexpr float Pitch = 10.f; // a cell and the gap after it
        constexpr float LineHeight = 16.f;
        constexpr float LegendWidth = 290.f;
        const auto colorOf = [](const ChunkCell cell) {
            switch (cell) {
                case ChunkCell::Active: return nk_rgb(70, 210, 255);
                case ChunkCell::Loaded: return nk_rgb(240, 180, 60);
                case ChunkCell::Queued: return nk_rgb(190, 110, 255);
                case ChunkCell::Saved: return nk_rgb(70, 125, 95);
                case ChunkCell::Unloaded: break;
            }
            return nk_rgb(45, 50, 62);
        };

        const auto& style = ctx->style.window;
        const sf::Vector2f mapSize{static_cast<float>(view.columns) * Pitch, static_cast<float>(view.rows) * Pitch};
        const sf::Vector2f size{std::max(mapSize.x, LegendWidth) + style.padding.x * 2.f + 4.f,
                                mapSize.y + 2.f * (LineHeight + style.spacing.y) + style.spacing.y +
                                    style.padding.y * 2.f + 4.f};
        const engine::ui::Panel<engine::ui::place::At> panel{.name = "ChunkMap", .size = size,
                                     .placement = {.position = {static_cast<float>(window.x) - size.x - 12.f, 12.f}},
                                     .style = engine::ui::PanelStyle::overlay(150)};
        panel.draw(ctx, window, [&] {
            nk_layout_row_dynamic(ctx, LineHeight, 1);
            nk_label(ctx, "Chunks (F1)", NK_TEXT_LEFT);

            nk_layout_row_dynamic(ctx, mapSize.y, 1);
            struct nk_rect area{};
            nk_widget(&area, ctx);
            auto* canvas = nk_window_get_canvas(ctx);
            const float left = area.x + (area.w - mapSize.x) / 2.f;
            const auto cellRect = [&](const int column, const int row, const float inset) {
                return nk_rect(left + static_cast<float>(column) * Pitch + inset,
                               area.y + static_cast<float>(row) * Pitch + inset, Cell - 2.f * inset, Cell - 2.f * inset);
            };
            for (int row = 0; row < view.rows; ++row) {
                for (int column = 0; column < view.columns; ++column) {
                    const auto cell = view.cells[static_cast<std::size_t>(row * view.columns + column)];
                    nk_fill_rect(canvas, cellRect(column, row, 0.f), 0.f, colorOf(cell));
                }
            }
            // the view, and where the run started
            nk_stroke_rect(canvas,
                           nk_rect(left + static_cast<float>(view.view.position.x) * Pitch - 1.5f,
                                   area.y + static_cast<float>(view.view.position.y) * Pitch - 1.5f,
                                   static_cast<float>(view.view.size.x) * Pitch + 2.f,
                                   static_cast<float>(view.view.size.y) * Pitch + 2.f),
                           0.f, 1.5f, nk_rgb(255, 255, 255));
            if (view.origin) nk_fill_rect(canvas, cellRect(view.origin->x, view.origin->y, 3.f), 0.f, nk_rgb(255, 255, 255));
            // chunk groups, outlined
            const auto groupColor = nk_rgb(255, 220, 90);
            for (const auto& group : view.groups) {
                nk_stroke_rect(canvas,
                               nk_rect(left + static_cast<float>(group.position.x) * Pitch - 0.5f,
                                       area.y + static_cast<float>(group.position.y) * Pitch - 0.5f,
                                       static_cast<float>(group.size.x) * Pitch, static_cast<float>(group.size.y) * Pitch),
                               0.f, 1.f, groupColor);
            }

            // what the colours mean
            nk_layout_row_dynamic(ctx, LineHeight, 1);
            struct nk_rect legend{};
            nk_widget(&legend, ctx);
            const auto* font = ctx->style.font;
            float x = legend.x;
            for (const auto& [cell, text] : {std::pair{ChunkCell::Active, "active"}, std::pair{ChunkCell::Loaded, "loaded"},
                                             std::pair{ChunkCell::Queued, "queued"}, std::pair{ChunkCell::Saved, "saved"}}) {
                nk_fill_rect(canvas, nk_rect(x, legend.y + (legend.h - Cell) / 2.f, Cell, Cell), 0.f, colorOf(cell));
                x += Cell + 3.f;
                const int length = static_cast<int>(std::char_traits<char>::length(text));
                const float width = font->width(font->userdata, font->height, text, length);
                nk_draw_text(canvas, nk_rect(x, legend.y + (legend.h - font->height) / 2.f, width, font->height), text,
                             length, font, nk_rgba(0, 0, 0, 0), nk_rgb(220, 225, 235));
                x += width + 10.f;
            }
            const auto* groupText = "group";
            const int groupLength = static_cast<int>(std::char_traits<char>::length(groupText));
            nk_stroke_rect(canvas, nk_rect(x, legend.y + (legend.h - Cell) / 2.f, Cell, Cell), 0.f, 1.f, groupColor);
            x += Cell + 3.f;
            nk_draw_text(canvas,
                         nk_rect(x, legend.y + (legend.h - font->height) / 2.f,
                                 font->width(font->userdata, font->height, groupText, groupLength), font->height),
                         groupText, groupLength, font, nk_rgba(0, 0, 0, 0), nk_rgb(220, 225, 235));
        });
    }

    RunMenuChoice GameHud::drawRunMenu(nk_context* ctx, const sf::Vector2u window, const RunMenuView& view) const {
        RunMenuChoice choice = RunMenuChoice::None;
        const auto body = [&] {
            engine::ui::labelRow(ctx, 30.f, {{view.gameOver ? "GAME OVER" : "PAUSED", NK_TEXT_CENTERED}});
            if (view.gameOver) {
                engine::ui::keyValueRows(ctx, 18.f, {{"Score", std::to_string(view.stats.score)},
                                         {"Kills", std::to_string(view.stats.kills)},
                                         {"Time survived", formatTime(view.stats.timeSurvived)},
                                         {"Wave", std::to_string(view.wave)}});
                engine::ui::labelRow(ctx, 18.f, {{view.newBestScore ? "New best score!" : std::format("Best {}", view.bestScore),
                                      NK_TEXT_CENTERED}});
            }
            engine::ui::spacer(ctx, 8.f);
            nk_layout_row_dynamic(ctx, 40.f, 1);
            if (!view.gameOver && engine::ui::button(ctx, "RESUME", &buttonSkin)) choice = RunMenuChoice::Resume;
            if (engine::ui::button(ctx, "RESTART", &buttonSkin)) choice = RunMenuChoice::Restart;
            if (engine::ui::button(ctx, "MAIN MENU", &buttonSkin)) choice = RunMenuChoice::MainMenu;
        };
        if (view.gameOver) gameOverPanel.draw(ctx, window, body);
        else pausePanel.draw(ctx, window, body);
        return choice;
    }

    sf::FloatRect GameHud::shopBounds(const sf::Vector2u window) {
        const struct nk_rect bounds = shopPanel.bounds(window);
        return {{bounds.x, bounds.y}, {bounds.w, bounds.h}};
    }

    std::optional<ShopChoice> GameHud::drawShop(nk_context* ctx, const sf::Vector2u window,
                                                 const ShopView& view) const {
        using Kind = ShopChoice::Kind;
        std::optional<ShopChoice> choice;
        const auto priceTag = [](const int price) { return std::format("{} scrap", price); };

        shopPanel.draw(ctx, window, [&] {
            engine::ui::labelRow(ctx, 26.f, {{std::format("SHOP - wave {} cleared", view.wave), NK_TEXT_CENTERED}});
            engine::ui::labelRow(ctx, 18.f, {{std::format("Scrap: {}", view.scrap), NK_TEXT_CENTERED}});

            // one row per offer: what it is, and a button only if it can be bought
            const auto& offers = view.shop.getOffers();
            for (std::size_t i = 0; i < offers.size(); ++i) {
                const auto& [item, sold] = offers[i];
                const bool spell = item.kind == scene_logic::ShopItemKind::Spell;
                std::string blocked;
                if (sold) blocked = "SOLD";
                else if (!(spell ? view.spellRoom : view.mountRoom)) blocked = spell ? "NO SLOT" : "NO MOUNT";
                else if (view.scrap < item.price) blocked = priceTag(item.price);
                engine::ui::weightedRow(ctx, 34.f, {0.6f, 0.4f},
                            [&] { nk_label(ctx, std::format("{} ({})", item.name, spell ? "spell" : "turret").c_str(),
                                           NK_TEXT_LEFT); },
                            [&] {
                                if (engine::ui::buttonOr(ctx, blocked, std::format("BUY {}", item.price), &buttonSkin)) {
                                    choice = ShopChoice{Kind::Buy, i};
                                }
                            });
            }

            constexpr int repairPrice = scene_logic::Shop::RepairPrice;
            const std::string repairBlocked = view.hull.full() ? "HULL FULL"
                                            : view.scrap < repairPrice ? priceTag(repairPrice)
                                                                       : "";
            engine::ui::weightedRow(ctx, 34.f, {0.6f, 0.4f},
                        [&] { nk_label(ctx, std::format("Hull repair +{:.0f}%",
                                                        scene_logic::Shop::RepairFraction * 100.f).c_str(),
                                       NK_TEXT_LEFT); },
                        [&] {
                            if (engine::ui::buttonOr(ctx, repairBlocked, std::format("REPAIR {}", repairPrice), &buttonSkin)) {
                                choice = ShopChoice{Kind::Repair};
                            }
                        });

            engine::ui::labelRow(ctx, 18.f, {{std::string(view.message), NK_TEXT_CENTERED}});
            nk_layout_row_dynamic(ctx, 40.f, 2);
            const int rerollPrice = view.shop.rerollPrice();
            const std::string rerollBlocked = view.scrap < rerollPrice ? std::format("Reroll {}", rerollPrice) : "";
            if (engine::ui::buttonOr(ctx, rerollBlocked, std::format("REROLL {}", rerollPrice), &buttonSkin)) {
                choice = ShopChoice{Kind::Reroll};
            }
            if (engine::ui::button(ctx, "NEXT WAVE", &buttonSkin)) choice = ShopChoice{Kind::Close};
        });
        return choice;
    }
}
