#include "game/UI/Ui.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <ranges>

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
        constexpr float PilotCardWidth = 264.f;
        constexpr float PilotCardHeight = 540.f;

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

    std::optional<PilotSelectChoice> Ui::pilotSelect(const PilotSelectView& view) {
        using Kind = PilotSelectChoice::Kind;
        std::optional<PilotSelectChoice> choice;
        const auto size = windowSize();
        const auto count = std::max<std::size_t>(view.cards.size(), 1);
        const auto perRow = std::clamp<std::size_t>(static_cast<std::size_t>((size.x - 48.f) / (PilotCardWidth + 8.f)), 1, count);
        const auto rows = (count + perRow - 1) / perRow;
        // room for the list's scrollbar and padding too
        const sf::Vector2f wanted{static_cast<float>(perRow) * (PilotCardWidth + 8.f) + 32.f + 16.f,
                                  32.f + TitleHeight + 8.f + static_cast<float>(rows) * (PilotCardHeight + 8.f) + ButtonHeight + 8.f + 16.f};
        // the cards scroll when they don't fit the window
        if (beginPanel("PilotSelect", centered(size, wanted), Look::Glass)) {
            nk_layout_row_dynamic(ctx, TitleHeight, 1);
            if (const auto place = cell(); place.valid) {
                haloText(canvas(), fonts.numberLarge, place.rect.x, baselineIn(fonts.numberLarge, place.rect), "CHOOSE YOUR PILOT", Cyan);
            }
            const float listHeight = std::max(80.f, centered(size, wanted).h - 32.f - TitleHeight - 8.f - ButtonHeight - 8.f);
            nk_layout_row_dynamic(ctx, listHeight, 1);
            if (nk_group_begin(ctx, "PilotCards", 0)) {
                if (view.cards.empty()) {
                    nk_layout_row_dynamic(ctx, 40.f, 1);
                    label("No pilots are defined (scripts/lua/pilots).", fonts.body, Worse, Align::Center);
                }
                for (std::size_t first = 0; first < view.cards.size(); first += perRow) {
                    nk_layout_row_static(ctx, PilotCardHeight, static_cast<int>(PilotCardWidth), static_cast<int>(perRow));
                    for (std::size_t index = first; index < std::min(first + perRow, view.cards.size()); ++index) {
                        const auto place = cell();
                        if (place.valid && pilotCard(view.cards[index], place.rect, place.input)) {
                            choice = PilotSelectChoice{Kind::Fly, view.cards[index].id};
                        }
                    }
                }
                nk_group_end(ctx);
            }
            middleRow(ctx, ButtonHeight, 160.f);
            skip();
            if (button("BACK", ButtonStyle::Secondary)) choice = PilotSelectChoice{Kind::Back};
            skip();
        }
        endPanel();
        return choice;
    }

    bool Ui::pilotCard(const PilotCardView& card, const struct nk_rect area, const bool input) {
        constexpr float Pad = 12.f;
        auto* paint = canvas();
        const auto glass = dither();
        frame(paint, area, card.locked ? Rule : PanelBorder, SlotFill, 4.f, 2.f, &glass);
        const float x = area.x + Pad;
        const float inner = area.w - 2.f * Pad;
        float y = area.y + Pad;

        const float nameWidth = fonts.numberLarge.width(card.name);
        haloText(paint, fonts.numberLarge, area.x + (area.w - nameWidth) / 2.f, y + 22.f, card.name, card.locked ? Label : Cyan);
        y += 32.f;
        // a locked pilot's ship is a dark shape
        if (card.image) sprite(paint, nk_rect(x, y, inner, 96.f), *card.image, card.locked ? nk_color{40, 44, 52, 255} : rgba(card.tint));
        y += 96.f + 10.f;

        const float lineGap = std::round(fonts.small.cap * 2.f);
        const auto lines = [&](const std::string_view words, const nk_color color, const std::size_t most) {
            std::size_t shown = 0;
            for (const auto& line : wrap(fonts.small, words, inner)) {
                if (shown++ >= most) break;
                text(paint, fonts.small, x, y + std::round((lineGap + fonts.small.cap) / 2.f), line, color);
                y += lineGap;
            }
        };
        const auto heading = [&](const std::string_view name) {
            text(paint, fonts.label, x, y + 12.f, name, Label);
            y += 18.f;
        };
        if (!card.description.empty()) {
            lines(card.description, TextDim, 3);
            y += 6.f;
        }
        heading("STATS");
        if (card.stats.empty()) lines("Even all round", TextDim, 1);
        for (const auto& [line, better] : card.stats) lines(line, better ? Better : Worse, 1);
        y += 6.f;
        heading("ABILITIES");
        if (card.abilities.empty()) lines("None", TextDim, 1);
        for (const auto& ability : card.abilities) lines(ability, Text, 2);
        y += 6.f;
        heading("KIT");
        lines(card.kit, TextDim, 3);

        // FLY at the bottom, or what it takes to unlock this pilot
        const float bottom = area.y + area.h - Pad;
        if (card.locked) {
            const auto hint = wrap(fonts.small, "LOCKED: " + card.lockedHint, inner);
            y = bottom - static_cast<float>(hint.size()) * lineGap;
            lines("LOCKED: " + card.lockedHint, Warn, hint.size());
            return false;
        }
        return drawButton(nk_rect(x, bottom - ButtonHeight, inner, ButtonHeight), "FLY", ButtonStyle::Primary, true, input);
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
                for (const auto& entry : view.entries) {
                    const bool locked = entry.state == State::Locked;
                    nk_layout_row_template_begin(ctx, 36.f);
                    nk_layout_row_template_push_static(ctx, 36.f);
                    nk_layout_row_template_push_dynamic(ctx);
                    nk_layout_row_template_push_static(ctx, 170.f);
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
                    if (first.valid && hovering(row)) {
                        hovered = &entry;
                        hoveredRow = row;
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
        return choice;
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
