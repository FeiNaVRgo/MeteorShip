#include "game/UI/Ui.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <ranges>
#include <string>
#include <vector>

#include "engine/UI/Nk.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

// The menus: main menu, save files, run slots, pilot select, collection, settings and
// graphics. Each draws one panel and returns what was pressed.

namespace ms::ui {
    using namespace draw;

    namespace {
        constexpr float TitleHeight = 34.f;
        constexpr float ButtonHeight = 40.f;
        // the pilot screen
        constexpr float SectionGap = 12.f;   // between its parts
        constexpr float SectionTitle = 34.f; // a part's title strip
        constexpr float PortraitSize = 48.f; // the portraits' pixels a side
        constexpr float PilotTileMin = 104.f; // a tile that shows a portrait at twice its size
        constexpr float PilotTileName = 20.f; // the name under it
        constexpr nk_color Silhouette{58, 76, 88, 255}; // a locked pilot: a dim shape in the dark

        struct nk_rect centered(const sf::Vector2f window, const sf::Vector2f size) {
            const float w = std::min(size.x, window.x - 16.f);
            const float h = std::min(size.y, window.y - 16.f);
            return nk_rect(std::round((window.x - w) / 2.f), std::round((window.y - h) / 2.f), w, h);
        }

        // a row with one cell `width` wide in the middle
        void middleRow(nk_context* ctx, const float height, const float width) {
            nk_layout_row_template_begin(ctx, height);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_push_static(ctx, width);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_end(ctx);
        }

        nk_color rgba(const sf::Color color) { return nk_rgba(color.r, color.g, color.b, color.a); }

        std::uint32_t hash32(std::uint32_t n) {
            n ^= n >> 16;
            n *= 0x7feb352dU;
            n ^= n >> 15;
            n *= 0x846ca68bU;
            n ^= n >> 16;
            return n;
        }

        // the tube light over the pilot: it hums, and every few seconds it may stutter
        float tubeLight(const float time) {
            const auto tick = static_cast<std::uint32_t>(time * 15.f);
            const auto spell = tick / 64u; // about four seconds
            const auto into = tick % 64u;
            if (hash32(spell) % 3u == 0u && into >= 20u && into < 28u && (hash32(tick) & 1u) != 0u) {
                return 0.35f + 0.3f * static_cast<float>(hash32(tick + 7u) % 100u) / 100.f;
            }
            return 0.92f + 0.05f * std::sin(time * 1.7f);
        }

        nk_color scaled(const nk_color color, const float by) {
            const auto channel = [by](const nk_byte value) {
                return static_cast<nk_byte>(std::clamp(std::lround(static_cast<float>(value) * by), 0L, 255L));
            };
            return nk_color{channel(color.r), channel(color.g), channel(color.b), color.a};
        }

        // a pilot's file number, the same every time: FNV-1a of its id
        std::uint32_t fileNumber(const std::string_view id) {
            std::uint32_t hash = 2166136261u;
            for (const char letter : id) hash = (hash ^ static_cast<unsigned char>(letter)) * 16777619u;
            return 1000u + hash % 9000u;
        }
    }

    MainMenuChoice Ui::mainMenu() {
        MainMenuChoice choice = MainMenuChoice::None;
        const auto size = windowSize();
        if (beginLayer("MenuTitle", true)) {
            auto* paint = canvas();
            const auto name = "METEORSHIP";
            const float width = fonts.title.width(name);
            haloText(paint, fonts.title, std::round((size.x - width) / 2.f), std::round(size.y / 2.f - 104.f), name, Cyan);
            const auto tagline = "A SPACE SHOOTER";
            text(paint, fonts.label, std::round((size.x - fonts.label.width(tagline)) / 2.f), std::round(size.y / 2.f - 76.f), tagline,
                 Label);
        }
        nk_end(ctx);

        const auto bounds = nk_rect(std::round(size.x / 2.f - 130.f), std::round(size.y / 2.f - 56.f), 260.f, 3.f * ButtonHeight + 2.f * 8.f + 32.f);
        if (beginPanel("MainMenu", bounds, Look::None)) {
            nk_layout_row_dynamic(ctx, ButtonHeight, 1);
            if (button("PLAY")) choice = MainMenuChoice::Play;
            if (button("SETTINGS", ButtonStyle::Secondary)) choice = MainMenuChoice::Settings;
            if (button("EXIT", ButtonStyle::Secondary)) choice = MainMenuChoice::Exit;
        }
        endPanel();
        return choice;
    }

    std::optional<SaveFilesChoice> Ui::saveFiles(const SaveFilesView& view) {
        using Kind = SaveFilesChoice::Kind;
        std::optional<SaveFilesChoice> choice;
        const float height = 32.f + TitleHeight + 8.f + static_cast<float>(view.rows.size()) * (44.f + 8.f + 2.f + 8.f) + ButtonHeight + 8.f;
        if (beginPanel("SaveFiles", centered(windowSize(), {620.f, height}), Look::Glass)) {
            nk_layout_row_dynamic(ctx, TitleHeight, 1);
            if (const auto place = cell(); place.valid) {
                haloText(canvas(), fonts.numberLarge, place.rect.x, baselineIn(fonts.numberLarge, place.rect), "SAVE FILES", Cyan);
            }
            for (int index = 0; index < static_cast<int>(view.rows.size()); ++index) {
                const auto& row = view.rows[static_cast<std::size_t>(index)];
                rule();
                nk_layout_row_template_begin(ctx, 44.f);
                nk_layout_row_template_push_static(ctx, 28.f);
                nk_layout_row_template_push_dynamic(ctx);
                nk_layout_row_template_push_static(ctx, 104.f);
                nk_layout_row_template_push_static(ctx, 104.f);
                nk_layout_row_template_end(ctx);
                label(std::to_string(index + 1), fonts.numberLarge, row.exists ? Cyan : Label);
                if (const auto place = cell(); place.valid) {
                    auto* paint = canvas();
                    if (!row.exists) {
                        text(paint, fonts.body, place.rect.x, place.rect.y + 16.f, "Empty", Label);
                        text(paint, fonts.small, place.rect.x, place.rect.y + 36.f, "Start a new save file here.", Label);
                    } else if (row.confirming) {
                        text(paint, fonts.body, place.rect.x, place.rect.y + 16.f, std::format("Delete {} and its runs?", row.name), Worse);
                        text(paint, fonts.small, place.rect.x, place.rect.y + 36.f, "It goes to the backups folder.", Label);
                    } else {
                        text(paint, fonts.body, place.rect.x, place.rect.y + 16.f, row.name, Text);
                        text(paint, fonts.small, place.rect.x, place.rect.y + 36.f,
                             std::format("Best {}  ·  {} played  ·  {}/{} runs", row.bestScore, row.playTime, row.runs, view.slotCount),
                             TextDim);
                    }
                }
                if (!row.exists) {
                    if (button("NEW")) choice = SaveFilesChoice{Kind::New, index};
                    skip();
                } else if (row.confirming) {
                    if (button("YES", ButtonStyle::Danger)) choice = SaveFilesChoice{Kind::ConfirmDelete, index};
                    if (button("NO", ButtonStyle::Secondary)) choice = SaveFilesChoice{Kind::CancelDelete, index};
                } else {
                    if (button("OPEN")) choice = SaveFilesChoice{Kind::Open, index};
                    if (button("DELETE", ButtonStyle::Danger)) choice = SaveFilesChoice{Kind::Delete, index};
                }
            }
            rule();
            middleRow(ctx, ButtonHeight, 160.f);
            skip();
            if (button("BACK", ButtonStyle::Secondary)) choice = SaveFilesChoice{Kind::Back};
            skip();
        }
        endPanel();
        return choice;
    }

    std::optional<RunSlotsChoice> Ui::runSlots(const RunSlotsView& view) {
        using Kind = RunSlotsChoice::Kind;
        std::optional<RunSlotsChoice> choice;
        const float height = 32.f + 36.f + 8.f + 40.f + 8.f + static_cast<float>(view.slots.size()) * (44.f + 8.f + 2.f + 8.f) + ButtonHeight + 8.f;
        if (beginPanel("RunSlots", centered(windowSize(), {620.f, height}), Look::Glass)) {
            nk_layout_row_template_begin(ctx, 36.f);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_push_static(ctx, 120.f);
            nk_layout_row_template_end(ctx);
            if (view.name.buffer && view.name.length) {
                engine::ui::StyleScope font(ctx);
                font.font(fonts.number.handle);
                nk_edit_string(ctx, NK_EDIT_FIELD, view.name.buffer, view.name.length, view.name.capacity - 1, nk_filter_default);
            } else {
                skip();
            }
            if (button("RENAME", ButtonStyle::Secondary)) choice = RunSlotsChoice{Kind::Rename};
            nk_layout_row_dynamic(ctx, 40.f, 1);
            if (const auto place = cell(); place.valid) {
                for (const auto [i, line] : std::views::enumerate(wrap(fonts.small, view.summary, place.rect.w))) {
                    if (i > 1) break;
                    text(canvas(), fonts.small, place.rect.x, place.rect.y + 14.f + static_cast<float>(i) * 18.f, line, TextDim);
                }
            }
            for (int slot = 0; slot < static_cast<int>(view.slots.size()); ++slot) {
                const auto& row = view.slots[static_cast<std::size_t>(slot)];
                rule();
                nk_layout_row_template_begin(ctx, 44.f);
                nk_layout_row_template_push_static(ctx, 70.f);
                nk_layout_row_template_push_dynamic(ctx);
                nk_layout_row_template_push_static(ctx, 116.f);
                nk_layout_row_template_push_static(ctx, 104.f);
                nk_layout_row_template_end(ctx);
                if (const auto place = cell(); place.valid) {
                    text(canvas(), fonts.label, place.rect.x, place.rect.y + 16.f, "SLOT", Label);
                    text(canvas(), fonts.numberLarge, place.rect.x, place.rect.y + 40.f, std::to_string(slot + 1), row.filled ? Cyan : Label);
                }
                if (const auto place = cell(); place.valid) {
                    auto* paint = canvas();
                    if (!row.filled) {
                        text(paint, fonts.body, place.rect.x, place.rect.y + 16.f, "Empty", Label);
                        text(paint, fonts.small, place.rect.x, place.rect.y + 36.f, "Start a new run here.", Label);
                    } else if (row.confirming) {
                        text(paint, fonts.body, place.rect.x, place.rect.y + 16.f, "Abandon this run for good?", Worse);
                        text(paint, fonts.small, place.rect.x, place.rect.y + 36.f, row.pilot, Label);
                    } else {
                        text(paint, fonts.body, place.rect.x, place.rect.y + 16.f, row.pilot, Text);
                        text(paint, fonts.small, place.rect.x + fonts.body.width(row.pilot) + 10.f, place.rect.y + 16.f,
                             "saved " + row.savedAt, Label);
                        text(paint, fonts.small, place.rect.x, place.rect.y + 36.f,
                             std::format("Wave {}  ·  score {}  ·  {}", row.wave, row.score, row.time), TextDim);
                    }
                }
                if (!row.filled) {
                    if (button("NEW RUN")) choice = RunSlotsChoice{Kind::NewRun, slot};
                    skip();
                } else if (row.confirming) {
                    if (button("YES", ButtonStyle::Danger)) choice = RunSlotsChoice{Kind::ConfirmAbandon, slot};
                    if (button("NO", ButtonStyle::Secondary)) choice = RunSlotsChoice{Kind::CancelAbandon, slot};
                } else {
                    if (button("CONTINUE")) choice = RunSlotsChoice{Kind::Continue, slot};
                    if (button("ABANDON", ButtonStyle::Danger)) choice = RunSlotsChoice{Kind::Abandon, slot};
                }
            }
            rule();
            nk_layout_row_dynamic(ctx, ButtonHeight, 2);
            if (button("COLLECTION", ButtonStyle::Secondary)) choice = RunSlotsChoice{Kind::Collection};
            if (button("BACK", ButtonStyle::Secondary)) choice = RunSlotsChoice{Kind::Back};
        }
        endPanel();
        return choice;
    }

    // ---- the pilot screen ---------------------------------------------------------
    //
    // It should feel like a cell, not a showroom: a mugshot wall under a tube light that
    // stutters, a ship drifting alone in a dark field, a file number, few words.

    std::optional<PilotSelectChoice> Ui::pilotSelect(const PilotSelectView& view) {
        using Kind = PilotSelectChoice::Kind;
        std::optional<PilotSelectChoice> choice;
        const auto size = windowSize();
        const auto bounds = centered(size, {1480.f, 860.f});
        const auto* shown = view.selected < view.cards.size() ? &view.cards[view.selected] : nullptr;
        if (beginPanel("PilotSelect", bounds, Look::Glass)) {
            const auto& pad = ctx->style.window.padding;
            const auto inner = nk_rect(bounds.x + pad.x, bounds.y + pad.y, bounds.w - 2.f * pad.x, bounds.h - 2.f * pad.y);
            // the list on the left, the selected pilot in four parts on the right
            const float leftWidth = std::round(std::clamp(inner.w * 0.25f, 280.f, 380.f));
            const auto left = nk_rect(inner.x, inner.y, leftWidth, inner.h);
            const float rightX = left.x + left.w + SectionGap;
            const float rightWidth = inner.x + inner.w - rightX;
            const float topHeight = std::round((inner.h - SectionGap) * 0.56f);
            const float columnWidth = std::floor((rightWidth - SectionGap) / 2.f);
            const auto portrait = nk_rect(rightX, inner.y, columnWidth, topHeight);
            const auto ship = nk_rect(rightX + columnWidth + SectionGap, inner.y, rightWidth - columnWidth - SectionGap, topHeight);
            const auto record = nk_rect(rightX, inner.y + topHeight + SectionGap, columnWidth, inner.h - topHeight - SectionGap);
            const auto stats = nk_rect(ship.x, record.y, ship.w, record.h);

            const auto open = std::ranges::count_if(view.cards, [](const PilotCardView& card) { return !card.locked; });
            section(left, "PILOTS", std::format("{}/{}", open, view.cards.size()));

            // START and BACK at the bottom; over them, what it takes to unlock a locked pilot
            constexpr float Inset = 12.f;
            const float buttonsY = left.y + left.h - Inset - ButtonHeight;
            const float lineGap = std::round(fonts.small.cap * 2.f);
            std::vector<std::string> hint;
            if (shown && shown->locked) hint = wrap(fonts.small, "LOCKED  -  " + shown->lockedHint, left.w - 2.f * Inset);
            if (hint.size() > 3) hint.resize(3);
            const float hintTop = buttonsY - 8.f - static_cast<float>(hint.size()) * lineGap;
            for (std::size_t i = 0; i < hint.size(); ++i) {
                const float top = hintTop + static_cast<float>(i) * lineGap;
                text(canvas(), fonts.small, left.x + Inset, top + std::round((lineGap + fonts.small.cap) / 2.f), hint[i], Warn);
            }
            const auto list = nk_rect(left.x + 8.f, left.y + SectionTitle, left.w - 16.f,
                                      (hint.empty() ? buttonsY : hintTop) - 8.f - (left.y + SectionTitle));

            // the tiles scroll in a group placed over the list's area
            nk_layout_space_begin(ctx, NK_STATIC, inner.h, 1);
            nk_layout_space_push(ctx, nk_layout_space_rect_to_local(ctx, list));
            if (nk_group_begin(ctx, "PilotTiles", 0)) {
                const auto& group = ctx->style.window;
                // the group keeps room for its scrollbar whether it shows or not
                const float usable = list.w - 2.f * group.group_padding.x - group.scrollbar_size.x;
                const float spacing = group.spacing.x;
                // as many to a row as still show a portrait at twice its size
                const int perRow = std::max(1, static_cast<int>((usable + spacing) / (PilotTileMin + spacing)));
                const float tileWidth = std::floor((usable - static_cast<float>(perRow - 1) * spacing) / static_cast<float>(perRow));
                if (view.cards.empty()) {
                    nk_layout_row_dynamic(ctx, 60.f, 1);
                    if (const auto place = cell(); place.valid) {
                        for (const auto [i, line] : std::views::enumerate(wrap(fonts.small, "No pilots are defined (scripts/lua/pilots).", place.rect.w))) {
                            text(canvas(), fonts.small, place.rect.x, place.rect.y + 14.f + static_cast<float>(i) * lineGap, line, Worse);
                        }
                    }
                }
                for (std::size_t first = 0; first < view.cards.size(); first += static_cast<std::size_t>(perRow)) {
                    nk_layout_row_static(ctx, tileWidth + PilotTileName, static_cast<int>(tileWidth), perRow);
                    const auto last = std::min(first + static_cast<std::size_t>(perRow), view.cards.size());
                    for (std::size_t index = first; index < last; ++index) {
                        const auto place = cell();
                        if (place.valid && pilotTile(view.cards[index], place.rect, index == view.selected, place.input) &&
                            index != view.selected) {
                            choice = PilotSelectChoice{Kind::Select, index};
                        }
                    }
                }
                nk_group_end(ctx);
            }
            nk_layout_space_end(ctx);

            constexpr float BackWidth = 96.f;
            if (drawButton(nk_rect(left.x + Inset, buttonsY, BackWidth, ButtonHeight), "BACK", ButtonStyle::Secondary, true, true)) {
                choice = PilotSelectChoice{Kind::Back};
            }
            const auto start = nk_rect(left.x + Inset + BackWidth + 8.f, buttonsY, left.w - 2.f * Inset - BackWidth - 8.f, ButtonHeight);
            if (drawButton(start, "START", ButtonStyle::Primary, shown && !shown->locked, true)) choice = PilotSelectChoice{Kind::Start};

            if (shown) {
                pilotPortrait(*shown, portrait);
                pilotShip(*shown, ship);
                pilotRecord(*shown, record);
                pilotStats(*shown, stats);
            } else {
                for (const auto& [area, title] : {std::pair{portrait, "PILOT"}, std::pair{ship, "SHIP"}, std::pair{record, "RECORD"},
                                                  std::pair{stats, "STATS"}}) {
                    section(area, title);
                }
            }
        }
        endPanel();
        return choice;
    }

    void Ui::section(const struct nk_rect area, const std::string_view title, const std::string_view note) {
        auto* paint = canvas();
        frame(paint, area, Rule, SlotFill, 4.f);
        // a small lit notch before the title, the way the HUD marks its parts
        rect(paint, nk_rect(area.x + 12.f, area.y + 12.f, 4.f, 10.f), CyanMid);
        text(paint, fonts.label, area.x + 22.f, area.y + 22.f, title, Label);
        if (!note.empty()) text(paint, fonts.label, area.x + area.w - 12.f - fonts.label.width(note), area.y + 22.f, note, SlotBorder);
        rect(paint, nk_rect(area.x + 8.f, area.y + SectionTitle - 6.f, area.w - 16.f, 2.f), Rule);
    }

    bool Ui::pilotTile(const PilotCardView& card, const struct nk_rect area, const bool selected, const bool input) {
        auto* paint = canvas();
        const bool hover = input && hovering(area);
        const bool clicked = hover && nk_input_is_mouse_click_in_rect(&ctx->input, NK_BUTTON_LEFT, area);
        const nk_color border = selected ? Cyan : hover ? CyanMid : card.locked ? Rule : SlotBorder;
        frame(paint, area, border, selected ? CyanDeep : PanelFill, 2.f);

        // the portrait standing on the tile's name strip (the ship for a pilot without one)
        const auto box = nk_rect(area.x + 4.f, area.y + 4.f, area.w - 8.f, area.h - 8.f - PilotTileName);
        if (card.portrait) {
            sprite(paint, box, *card.portrait, card.locked ? Silhouette : selected ? White : nk_color{200, 208, 212, 255},
                   {.bottom = true});
        } else if (card.ship) {
            sprite(paint, box, *card.ship, card.locked ? Silhouette : rgba(card.shipTint));
        }
        const auto strip = nk_rect(area.x, area.y + area.h - PilotTileName - 2.f, area.w, PilotTileName);
        textIn(paint, fonts.label, strip, card.name, selected ? Cyan : card.locked ? SlotBorder : Label, Align::Center);
        return clicked;
    }

    void Ui::pilotPortrait(const PilotCardView& card, const struct nk_rect area) {
        auto* paint = canvas();
        const float light = tubeLight(time);
        section(area, "PILOT", std::format("FILE {:04}", fileNumber(card.id)));
        const float nameBaseline = area.y + SectionTitle + 26.f;
        haloText(paint, fonts.numberLarge, area.x + 14.f, nameBaseline, card.name, card.locked ? Label : Cyan);

        // the wall behind: a height chart, lit by a tube above
        const auto wall = nk_rect(area.x + 2.f, nameBaseline + 12.f, area.w - 4.f, area.y + area.h - 2.f - (nameBaseline + 12.f));
        const auto inside = paint->clip;
        nk_push_scissor(paint, wall);
        rect(paint, wall, PanelFill);
        // the light's pool: a stepped cone, brighter towards the top
        for (int step = 0; step < 6; ++step) {
            const float t = static_cast<float>(step) / 6.f;
            const float width = wall.w * (0.30f + 0.55f * t);
            const float top = wall.y + wall.h * 0.12f * static_cast<float>(step);
            rect(paint, nk_rect(std::round(wall.x + (wall.w - width) / 2.f), std::round(top), std::round(width), wall.h - (top - wall.y)),
                 nk_color{127, 243, 255, static_cast<nk_byte>(std::lround(5.f * light))});
        }
        const float scale = card.portrait ? std::clamp(std::floor(std::min((wall.w - 40.f) / PortraitSize, (wall.h - 6.f) / PortraitSize)), 1.f, 8.f)
                                          : 4.f;
        // a line every four of the portrait's pixels, a numbered one every twelve
        const float bottom = wall.y + wall.h;
        for (int line = 1; bottom - static_cast<float>(line) * 4.f * scale > wall.y; ++line) {
            const float y = std::round(bottom - static_cast<float>(line) * 4.f * scale);
            const bool major = line % 3 == 0;
            rect(paint, nk_rect(wall.x, y, wall.w, 2.f), scaled(major ? SlotBorder : Rule, light));
            // numbered where its number clears the wall's top
            if (major && y - 4.f - fonts.label.cap * 2.f > wall.y) {
                const auto mark = std::to_string(110 + line * 10);
                text(paint, fonts.label, wall.x + wall.w - 10.f - fonts.label.width(mark), y - 4.f, mark, scaled(SlotBorder, light));
                text(paint, fonts.label, wall.x + 8.f, y - 4.f, mark, scaled(SlotBorder, light));
            }
        }
        if (card.portrait) {
            const auto tint = card.locked ? Silhouette : scaled(White, light);
            sprite(paint, nk_rect(wall.x, wall.y, wall.w, wall.h), *card.portrait, tint, {.most = scale, .bottom = true});
        } else if (card.ship) {
            sprite(paint, wall, *card.ship, card.locked ? Silhouette : scaled(rgba(card.shipTint), light), {.most = scale});
        }
        nk_push_scissor(paint, inside);
    }

    void Ui::pilotShip(const PilotCardView& card, const struct nk_rect area) {
        auto* paint = canvas();
        section(area, "SHIP");
        const float nameBaseline = area.y + SectionTitle + 26.f;
        haloText(paint, fonts.numberLarge, area.x + 14.f, nameBaseline, card.shipName, Text);

        // its numbers along the bottom, as this pilot flies it
        constexpr float StripHeight = 50.f;
        const auto strip = nk_rect(area.x + 14.f, area.y + area.h - 12.f - StripHeight, area.w - 28.f, StripHeight);
        if (!card.shipNumbers.empty()) {
            const float columnWidth = strip.w / static_cast<float>(card.shipNumbers.size());
            for (const auto [i, number] : std::views::enumerate(card.shipNumbers)) {
                const float x = strip.x + static_cast<float>(i) * columnWidth;
                text(paint, fonts.label, x, strip.y + 14.f, number.name, Label);
                text(paint, fonts.numberLarge, x, strip.y + strip.h - 4.f, number.value, Text);
            }
        }

        // a dark field with a few far stars drifting past, and the ship in it, small
        const auto field = nk_rect(area.x + 8.f, nameBaseline + 12.f, area.w - 16.f, strip.y - 10.f - (nameBaseline + 12.f));
        const auto inside = paint->clip;
        nk_push_scissor(paint, field);
        rect(paint, field, Background);
        for (std::uint32_t star = 0; star < 26; ++star) {
            const float across = static_cast<float>(hash32(star * 2u + 1u) % 1000u) / 1000.f;
            const float down = static_cast<float>(hash32(star * 2u + 2u) % 1000u) / 1000.f;
            const float drift = 2.f + static_cast<float>(star % 4u) * 1.5f; // pixels a second
            const float x = field.x + std::fmod(across * field.w + field.w - std::fmod(time * drift, field.w), field.w);
            const float y = field.y + down * field.h;
            const float glow = (0.25f + 0.4f * static_cast<float>(hash32(star * 7u) % 100u) / 100.f) *
                               (0.75f + 0.25f * std::sin(time * (0.4f + 0.23f * static_cast<float>(star % 5u)) + static_cast<float>(star)));
            const float side = star % 9u == 0u ? 4.f : 2.f;
            rect(paint, nk_rect(std::floor(x / 2.f) * 2.f, std::floor(y / 2.f) * 2.f, side, side), scaled(TextDim, glow));
        }
        if (card.ship) {
            // it hangs there, barely moving
            const float bob = std::round(std::sin(time * 0.8f) * 3.f);
            sprite(paint, nk_rect(field.x, field.y + bob, field.w, field.h), *card.ship, rgba(card.shipTint), {.most = 4.f});
        }
        text(paint, fonts.label, field.x + 10.f, field.y + field.h - 10.f, "NO ESCORT ASSIGNED", SlotBorder);
        nk_push_scissor(paint, inside);
    }

    void Ui::pilotRecord(const PilotCardView& card, const struct nk_rect area) {
        auto* paint = canvas();
        section(area, "RECORD");
        const float x = area.x + 14.f;
        const float width = area.w - 28.f;
        const float bottom = area.y + area.h - 12.f;
        float y = area.y + SectionTitle + 2.f;
        // lines of text while they fit
        const auto lines = [&](const std::string_view words, const draw::Font& font, const nk_color color) {
            const float gap = std::round(font.cap * 2.2f);
            for (const auto& line : wrap(font, words, width)) {
                if (y + gap > bottom) return;
                text(paint, font, x, y + std::round((gap + font.cap) / 2.f), line, color);
                y += gap;
            }
        };
        const auto heading = [&](const std::string_view name) {
            if (y + 24.f > bottom) return;
            y += 8.f;
            text(paint, fonts.label, x, y + 12.f, name, Label);
            y += 20.f;
        };

        lines(card.description.empty() ? "No record." : card.description, fonts.body, TextDim);
        heading("ABILITIES");
        if (card.abilities.empty()) lines("None", fonts.small, Label);
        for (const auto& ability : card.abilities) {
            if (y + 40.f > bottom) break;
            float after = x;
            if (!ability.key.empty()) after += keycap(paint, fonts.labelBold, x, y + 9.f, keyName(ability.key), CyanDeep, Cyan) + 8.f;
            text(paint, fonts.body, after, y + 14.f, ability.name, Text);
            y += 22.f;
            if (!ability.detail.empty()) lines(ability.detail, fonts.small, Label);
            y += 4.f;
        }
        heading("KIT");
        lines(card.kit, fonts.small, TextDim);
    }

    void Ui::pilotStats(const PilotCardView& card, const struct nk_rect area) {
        auto* paint = canvas();
        section(area, "STATS");
        if (card.stats.empty()) return;
        const float x = area.x + 14.f;
        const float top = area.y + SectionTitle + 4.f;
        const float rowHeight = std::min(34.f, (area.y + area.h - 12.f - top) / static_cast<float>(card.stats.size()));
        float nameWidth = 0.f;
        for (const auto& stat : card.stats) nameWidth = std::max(nameWidth, fonts.label.width(stat.name));
        nameWidth += 16.f;
        constexpr float ValueWidth = 64.f;
        // ten cells either side of the middle, one for every 5 %
        constexpr int Cells = 10;
        const float barWidth = area.w - 28.f - nameWidth - ValueWidth;
        const float cellWidth = std::max(2.f, std::floor((barWidth - 4.f) / (2.f * Cells)));
        const float middle = std::round(x + nameWidth + Cells * cellWidth);
        for (const auto [i, stat] : std::views::enumerate(card.stats)) {
            const float rowTop = std::round(top + static_cast<float>(i) * rowHeight);
            const float centerY = rowTop + std::round(rowHeight / 2.f);
            const bool better = stat.percent > 0;
            const bool same = stat.percent == 0;
            text(paint, fonts.label, x, centerY + 5.f, stat.name, same ? Label : Text);
            const int lit = std::min(Cells, (std::abs(stat.percent) + 4) / 5);
            for (int cellIndex = 0; cellIndex < Cells; ++cellIndex) {
                // outward from the middle: worse to the left, better to the right
                const bool leftOn = !same && !better && cellIndex < lit;
                const bool rightOn = better && cellIndex < lit;
                const float offset = static_cast<float>(cellIndex) * cellWidth;
                rect(paint, nk_rect(middle - 2.f - offset - cellWidth + 2.f, centerY - 5.f, cellWidth - 2.f, 10.f), leftOn ? Worse : BarOff);
                rect(paint, nk_rect(middle + 2.f + offset, centerY - 5.f, cellWidth - 2.f, 10.f), rightOn ? Better : BarOff);
            }
            rect(paint, nk_rect(middle - 1.f, centerY - 8.f, 2.f, 16.f), Label);
            const auto value = same ? std::string("-") : std::format("{:+}%", stat.percent);
            text(paint, fonts.number, area.x + area.w - 14.f - fonts.number.width(value), centerY + 6.f, value,
                 same ? Label : better ? Better : Worse);
        }
    }

    std::optional<CollectionChoice> Ui::collection(const CollectionView& view) {
        using Kind = CollectionChoice::Kind;
        using State = CollectionEntryView::State;
        std::optional<CollectionChoice> choice;
        const auto size = windowSize();
        const auto bounds = centered(size, {640.f, std::min(640.f, size.y - 32.f)});
        const CollectionEntryView* hovered = nullptr;
        struct nk_rect hoveredRow{};
        if (beginPanel("Collection", bounds, Look::Glass)) {
            nk_layout_row_dynamic(ctx, TitleHeight, 1);
            if (const auto place = cell(); place.valid) {
                haloText(canvas(), fonts.numberLarge, place.rect.x, baselineIn(fonts.numberLarge, place.rect), view.title, Cyan);
            }
            nk_layout_row_dynamic(ctx, 36.f, 3);
            for (int tab = 0; tab < static_cast<int>(view.tabs.size()); ++tab) {
                if (button(view.tabs[static_cast<std::size_t>(tab)], tab == view.tab ? ButtonStyle::TabActive : ButtonStyle::Tab) &&
                    tab != view.tab) {
                    choice = CollectionChoice{Kind::Tab, tab};
                }
            }
            nk_layout_row_dynamic(ctx, 18.f, 1);
            label(view.summary, fonts.small, TextDim, Align::Center);

            // the list scrolls; the tabs and BACK stay put
            const float listHeight = std::max(80.f, bounds.h - 32.f - TitleHeight - 36.f - 18.f - ButtonHeight - 4.f * 8.f);
            nk_layout_row_dynamic(ctx, listHeight, 1);
            if (nk_group_begin(ctx, "CollectionList", 0)) {
                // the pilots' rows end in INFO (a locked one's in nothing)
                const bool infoColumn = std::ranges::any_of(view.entries, [](const CollectionEntryView& entry) { return entry.pilot != nullptr; });
                for (const auto [index, entry] : std::views::enumerate(view.entries)) {
                    const bool locked = entry.state == State::Locked;
                    nk_layout_row_template_begin(ctx, 36.f);
                    nk_layout_row_template_push_static(ctx, 36.f);
                    nk_layout_row_template_push_dynamic(ctx);
                    nk_layout_row_template_push_static(ctx, 170.f);
                    if (infoColumn) nk_layout_row_template_push_static(ctx, 72.f);
                    nk_layout_row_template_end(ctx);
                    const auto first = cell();
                    if (first.valid) {
                        auto* paint = canvas();
                        if (locked) {
                            dashed(paint, first.rect, SlotEmpty);
                            textIn(paint, fonts.numberLarge, first.rect, "?", Label, Align::Center);
                        } else {
                            const auto colors = entry.spell ? colorsOf(kindOf(*entry.spell)) : KindColors{CyanMid, SlotFill};
                            frame(paint, first.rect, colors.line, colors.fill, 2.f);
                            if (entry.icon) sprite(paint, inset(first.rect, 4.f), *entry.icon, rgba(entry.tint));
                        }
                    }
                    label(locked ? "???" : entry.name, fonts.body, locked ? Label : entry.state == State::Found ? Text : TextDim);
                    const auto last = cell();
                    if (last.valid) {
                        const auto stateText = locked ? "LOCKED" : entry.state == State::Found ? "FOUND" : "NOT FOUND YET";
                        textIn(canvas(), fonts.label, last.rect, stateText, locked ? Warn : entry.state == State::Found ? Better : Label,
                               Align::Right);
                    }
                    const auto row = nk_rect(first.rect.x, first.rect.y, last.rect.x + last.rect.w - first.rect.x, first.rect.h);
                    if (first.valid && hovering(row) && !view.info) {
                        hovered = &entry;
                        hoveredRow = row;
                    }
                    if (infoColumn) {
                        if (!entry.pilot) skip();
                        else if (button("INFO", ButtonStyle::Secondary)) {
                            choice = CollectionChoice{Kind::Info, 0, static_cast<std::size_t>(index)};
                        }
                    }
                }
                nk_group_end(ctx);
            }
            middleRow(ctx, ButtonHeight, 160.f);
            skip();
            if (button("BACK", ButtonStyle::Secondary)) choice = CollectionChoice{Kind::Back};
            skip();

            // how to unlock it, or what a pilot is like, as a tooltip
            if (hovered && (hovered->state == State::Locked || (!hovered->spell && !hovered->turret)) && !hovered->detail.empty()) {
                engine::ui::StyleScope tip(ctx);
                tip.item(&ctx->style.window.fixed_background, nk_style_item_color(PanelFill));
                tip.font(fonts.small.handle);
                nk_tooltip(ctx, (hovered->state == State::Locked ? "To unlock: " + hovered->detail : hovered->detail).c_str());
            }
        }
        endPanel();
        // a found or unlocked spell's or turret's card beside its row
        if (hovered && hovered->state != State::Locked && (hovered->spell || hovered->turret)) {
            const auto info = hovered->spell ? inventory::describe(*hovered->spell) : inventory::describe(*hovered->turret);
            itemCard("CollectionCard", {bounds.x + bounds.w + 8.f, hoveredRow.y}, info, hovered->icon, hovered->turret);
        }
        // a pilot's file over all of it
        if (view.info && pilotFile(*view.info)) choice = CollectionChoice{Kind::CloseInfo};
        return choice;
    }

    bool Ui::pilotFile(const PilotCardView& card) {
        bool close = false;
        const auto size = windowSize();
        const auto screen = nk_rect(0.f, 0.f, size.x, size.y);
        // a window over the whole screen, so nothing under it takes the mouse
        nk_window_set_bounds(ctx, "PilotFile", screen);
        if (nk_begin(ctx, "PilotFile", screen, NK_WINDOW_NO_SCROLLBAR)) {
            auto* paint = canvas();
            nk_push_scissor(paint, screen);
            rect(paint, screen, nk_color{2, 4, 8, 210});
            const float w = std::min(1400.f, size.x - 48.f);
            const float h = std::min(860.f, size.y - 48.f);
            const auto bounds = nk_rect(std::round((size.x - w) / 2.f), std::round((size.y - h) / 2.f), w, h);
            const auto glass = dither();
            frame(paint, bounds, PanelBorder, PanelFill, 4.f, 2.f, &glass);

            // the portrait big on the left; the ship over the record and the stats on the right
            const auto inner = inset(bounds, 16.f);
            const float bodyHeight = inner.h - ButtonHeight - SectionGap;
            const float portraitWidth = std::round(std::clamp(inner.w * 0.4f, 300.f, 560.f));
            const float rightX = inner.x + portraitWidth + SectionGap;
            const float rightWidth = inner.x + inner.w - rightX;
            const float shipHeight = std::round((bodyHeight - SectionGap) * 0.46f);
            const float halfWidth = std::floor((rightWidth - SectionGap) / 2.f);
            const float lowerY = inner.y + shipHeight + SectionGap;
            pilotPortrait(card, nk_rect(inner.x, inner.y, portraitWidth, bodyHeight));
            pilotShip(card, nk_rect(rightX, inner.y, rightWidth, shipHeight));
            pilotRecord(card, nk_rect(rightX, lowerY, halfWidth, inner.y + bodyHeight - lowerY));
            pilotStats(card, nk_rect(rightX + halfWidth + SectionGap, lowerY, rightWidth - halfWidth - SectionGap,
                                     inner.y + bodyHeight - lowerY));

            constexpr float CloseWidth = 160.f;
            const auto closeButton = nk_rect(inner.x + inner.w - CloseWidth, inner.y + inner.h - ButtonHeight, CloseWidth, ButtonHeight);
            if (drawButton(closeButton, "CLOSE", ButtonStyle::Secondary, true, true)) close = true;
            text(paint, fonts.label, inner.x, closeButton.y + 26.f, "ESC TO CLOSE", SlotBorder);
            // a click in the dark around the file closes it too
            const auto& mouse = ctx->input;
            if (nk_input_is_mouse_click_in_rect(&mouse, NK_BUTTON_LEFT, screen) && !nk_input_is_mouse_hovering_rect(&mouse, bounds)) {
                close = true;
            }
        }
        nk_end(ctx);
        return close;
    }

    SettingsChoice Ui::settings(const SettingsView& view) {
        SettingsChoice choice;
        const auto combo = [&](const std::span<const std::string> options, const int selected) -> std::optional<int> {
            if (options.empty()) {
                skip();
                return std::nullopt;
            }
            std::vector<const char*> items;
            items.reserve(options.size());
            for (const auto& option : options) items.push_back(option.c_str());
            // the list that opens is a popup: it needs a background of its own
            engine::ui::StyleScope popup(ctx);
            popup.item(&ctx->style.window.fixed_background, nk_style_item_color(PanelFill));
            const int now = std::clamp(nk_combo(ctx, items.data(), static_cast<int>(items.size()), selected, 26, nk_vec2(400.f, 220.f)),
                                       0, static_cast<int>(items.size()) - 1);
            return now != selected ? std::optional(now) : std::nullopt;
        };

        if (beginPanel("Settings", centered(windowSize(), {600.f, 300.f}), Look::Glass)) {
            nk_layout_row_dynamic(ctx, TitleHeight, 1);
            if (const auto place = cell(); place.valid) {
                haloText(canvas(), fonts.numberLarge, place.rect.x, baselineIn(fonts.numberLarge, place.rect), "SETTINGS", Cyan);
            }
            rule();
            const auto row = [&] {
                nk_layout_row_template_begin(ctx, 32.f);
                nk_layout_row_template_push_static(ctx, 130.f);
                nk_layout_row_template_push_dynamic(ctx);
                nk_layout_row_template_push_static(ctx, 56.f);
                nk_layout_row_template_end(ctx);
            };
            row();
            label("DRAWING", fonts.label, Label);
            choice.drawing = combo(view.drawingOptions, view.drawing);
            skip();
            row();
            label("COLLISION", fonts.label, Label);
            choice.collision = combo(view.collisionOptions, view.collision);
            skip();
            row();
            label("VOLUME", fonts.label, Label);
            float volume = view.volume;
            if (nk_slider_float(ctx, 0.f, &volume, 1.f, 0.05f)) choice.volume = volume;
            label(std::format("{}%", static_cast<int>(std::lround(volume * 100.f))), fonts.number, Text, Align::Right);
            nk_layout_row_dynamic(ctx, 20.f, 1);
            label(view.rendererNote, fonts.small, TextDim);
            rule();
            nk_layout_row_dynamic(ctx, ButtonHeight, 2);
            if (button("GRAPHICS", ButtonStyle::Secondary)) choice.graphics = true;
            if (button("BACK")) choice.back = true;
        }
        endPanel();
        return choice;
    }

    GraphicsChoice Ui::graphicsSettings(const GraphicsView& view) {
        GraphicsChoice choice;
        std::array<std::vector<std::size_t>, 2> columns;
        for (std::size_t i = 0; i < view.rows.size(); ++i) {
            columns[static_cast<std::size_t>(std::clamp(view.rows[i].column, 0, 1))].push_back(i);
        }
        const auto lines = std::max(columns[0].size(), columns[1].size());
        const float height = 32.f + TitleHeight + 8.f + 2.f + 8.f + 16.f + 8.f + static_cast<float>(lines) * (32.f + 8.f) + 2.f + 8.f +
                             ButtonHeight + 8.f;
        if (beginPanel("Graphics", centered(windowSize(), {680.f, height}), Look::Glass)) {
            nk_layout_row_dynamic(ctx, TitleHeight, 1);
            if (const auto place = cell(); place.valid) {
                haloText(canvas(), fonts.numberLarge, place.rect.x, baselineIn(fonts.numberLarge, place.rect), "GRAPHICS", Cyan);
            }
            rule();
            const auto row = [&](const float height) {
                nk_layout_row_template_begin(ctx, height);
                nk_layout_row_template_push_static(ctx, 120.f);
                nk_layout_row_template_push_dynamic(ctx);
                nk_layout_row_template_push_static(ctx, 24.f);
                nk_layout_row_template_push_static(ctx, 120.f);
                nk_layout_row_template_push_dynamic(ctx);
                nk_layout_row_template_end(ctx);
            };
            row(16.f);
            label("EFFECTS", fonts.label, CyanMid);
            skip(2);
            label("LIGHTING", fonts.label, CyanMid);
            skip();
            const auto control = [&](const std::size_t index) {
                const auto& entry = view.rows[index];
                label(entry.label, fonts.label, Label);
                if (entry.toggle) {
                    nk_bool on = entry.on ? nk_true : nk_false;
                    if (nk_checkbox_label(ctx, "", &on)) {
                        choice.row = index;
                        choice.on = on != nk_false;
                    }
                } else {
                    float value = entry.value;
                    if (nk_slider_float(ctx, entry.min, &value, entry.max, entry.step)) {
                        choice.row = index;
                        choice.value = value;
                    }
                }
            };
            for (std::size_t line = 0; line < lines; ++line) {
                row(32.f);
                if (line < columns[0].size()) control(columns[0][line]);
                else skip(2);
                skip();
                if (line < columns[1].size()) control(columns[1][line]);
                else skip(2);
            }
            rule();
            nk_layout_row_dynamic(ctx, ButtonHeight, 2);
            if (button("DEFAULTS", ButtonStyle::Secondary)) choice.defaults = true;
            if (button("BACK")) choice.back = true;
        }
        endPanel();
        return choice;
    }
}
