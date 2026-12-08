#include "game/UI/Ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

// A run's screens: the HUD over the game, the pickup prompt, item cards, the shop and the
// pause / game over menu.

namespace ms::ui {
    using namespace draw;

    namespace {
        constexpr float Margin = 16.f;
        constexpr float TileSize = 48.f;
        constexpr float StatusWidth = 240.f;
        constexpr float CardWidth = 272.f;
        constexpr float CardPadding = 14.f;
        constexpr float CardRow = 20.f;
        constexpr float CardIcon = 40.f;
        constexpr float CardSpell = 28.f;
        constexpr float MessageSeconds = 4.f;
        constexpr float ShopWidth = 340.f;

        // a key's name as short as it can be shown: "LShift" -> "SHIFT"
        std::string keyName(const std::string_view key) {
            if (key == "LShift" || key == "RShift") return "SHIFT";
            if (key == "LControl" || key == "RControl") return "CTRL";
            if (key == "LAlt" || key == "RAlt") return "ALT";
            std::string name(key);
            for (auto& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return name;
        }

        std::string upper(std::string text) {
            for (auto& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return text;
        }

        // a line of text on a dark strip, centred on x
        void backedText(nk_command_buffer* canvas, const Font& font, const float centerX, const float top,
                        const std::string_view text, const nk_color color) {
            const float width = font.width(text);
            const auto strip = nk_rect(std::round(centerX - width / 2.f - 8.f), top, std::round(width + 16.f), font.cap + 12.f);
            rect(canvas, strip, Backing);
            textIn(canvas, font, strip, text, color, Align::Center);
        }
    }

    Kind Ui::kindOf(const inventory::Spell& spell) {
        auto& kinds = loadoutState.kinds;
        if (const auto found = kinds.find(&spell); found != kinds.end()) return found->second;
        const auto kind = draw::kindOf(inventory::describe(spell).kind);
        kinds.emplace(&spell, kind);
        return kind;
    }

    void Ui::combatHud(const CombatHudView& view) {
        if (!beginLayer("Hud", true)) {
            nk_end(ctx);
            return;
        }
        auto* paint = canvas();
        const auto size = windowSize();

        // ---- top left: each turret's sprite, aim and mana; the loadout takes over on TAB ----
        if (!view.loadoutOpen) {
            const auto& inventory = view.inventory;
            const auto mounts = inventory.turretMountCount();
            constexpr float Pad = 8.f;
            constexpr float Gap = 8.f;
            const float row = static_cast<float>(mounts) * TileSize + static_cast<float>(mounts > 0 ? mounts - 1 : 0) * Gap;
            const float width = std::max(row, 216.f) + 2.f * Pad;
            const float height = Pad + 14.f + 8.f + TileSize + 12.f + 10.f + 22.f + Pad;
            const auto box = nk_rect(Margin, Margin, width, height);
            rect(paint, box, Backing);

            const float x = box.x + Pad;
            float y = box.y + Pad;
            text(paint, fonts.label, x, y + fonts.label.cap + 2.f, "TURRETS", Label);
            const float hintWidth = fonts.small.width("loadout");
            text(paint, fonts.small, box.x + box.w - Pad - hintWidth, y + fonts.label.cap + 2.f, "loadout", Label);
            const float keyWidth = fonts.labelBold.width("TAB") + 10.f;
            keycap(paint, fonts.labelBold, box.x + box.w - Pad - hintWidth - 6.f - keyWidth, y + 7.f, "TAB", CyanDeep, Cyan);
            y += 14.f + 8.f;

            for (std::size_t i = 0; i < mounts; ++i) {
                const auto tile = nk_rect(x + static_cast<float>(i) * (TileSize + Gap), y, TileSize, TileSize);
                const auto* turret = inventory.turretAt(i);
                if (!turret) {
                    dashed(paint, tile, SlotEmpty);
                    continue;
                }
                const bool manual = turret->getTargetMode() == inventory::TurretTargetMode::Manual;
                frame(paint, tile, manual ? Cyan : CyanMid, SlotFill, 2.f);
                if (const auto* icon = turret->getIcon()) sprite(paint, inset(tile, 5.f), *icon);
                const auto tag = nk_rect(tile.x + tile.w - 14.f, tile.y, 14.f, 14.f);
                rect(paint, tag, manual ? Cyan : Background);
                textIn(paint, fonts.labelBold, tag, manual ? "M" : "A", manual ? Ink : Label, Align::Center);

                const auto& stats = turret->getStats();
                const float mana = stats.manaMax > 0.f ? turret->getMana() / stats.manaMax : 0.f;
                ticks(paint, nk_rect(tile.x, tile.y + tile.h + 3.f, tile.w, 4.f), mana, Cyan, BarOff);
                if (turret->getRechargeRemaining() > 0.f && stats.rechargeTime > 0.f) {
                    const float left = std::clamp(turret->getRechargeRemaining() / stats.rechargeTime, 0.f, 1.f);
                    rect(paint, nk_rect(tile.x, tile.y + tile.h + 9.f, std::round(tile.w * left), 2.f), Text);
                }
            }
            y += TileSize + 12.f + 10.f;

            int carried = 0;
            for (std::size_t i = 0; i < inventory.spellSlotCount(); ++i) {
                if (inventory.hasItem({inventory::SlotCollection::SpellInventory, i})) ++carried;
            }
            rect(paint, nk_rect(x, y - 8.f, width - 2.f * Pad, 2.f), Rule);
            text(paint, fonts.label, x, y + 12.f, "BACKPACK", Label);
            const auto count = std::format("{}/{}", carried, inventory.spellSlotCount());
            text(paint, fonts.number, x + fonts.label.width("BACKPACK") + 10.f, y + 12.f, count, Text);
        }

        // ---- top centre: the wave, the time, news ----
        {
            // between the loadout panel and the status column while the loadout is open
            const auto& panel = loadoutState.panel;
            const float center = view.loadoutOpen && panel.size.x > 0.f
                                     ? std::round((panel.position.x + panel.size.x + size.x - Margin - StatusWidth) / 2.f)
                                     : std::round(size.x / 2.f);
            const auto wave = view.wave > 0 ? std::to_string(view.wave) : std::string("-");
            const auto clock = formatTime(view.stats.timeSurvived);
            const float waveWidth = fonts.label.width("WAVE") + 8.f + fonts.numberLarge.width(wave) + 10.f + fonts.number.width(clock);
            float x = std::round(center - waveWidth / 2.f);
            const float baseline = Margin + 24.f;
            text(paint, fonts.label, x, baseline, "WAVE", Label);
            x += fonts.label.width("WAVE") + 8.f;
            haloText(paint, fonts.numberLarge, x, baseline, wave, Cyan);
            x += fonts.numberLarge.width(wave) + 10.f;
            text(paint, fonts.number, x, baseline, clock, TextDim);
            float top = baseline + 10.f;
            if (!view.waveNote.empty()) {
                const auto note = upper(view.waveNote);
                text(paint, fonts.label, std::round(center - fonts.label.width(note) / 2.f), top + 12.f, note, Warn);
                top += 20.f;
            }
            for (const auto& line : view.news) {
                backedText(paint, fonts.body, center, top, line, Text);
                top += fonts.body.cap + 16.f;
            }
        }

        // ---- top right: hull, abilities, score ----
        {
            const float left = size.x - Margin - StatusWidth;
            float y = Margin;
            const auto& hull = view.hull;
            text(paint, fonts.label, left, y + 20.f, "HULL", Label);
            if (hull.present) {
                const auto max = std::format("/{}", static_cast<int>(std::ceil(hull.max)));
                const auto now = std::to_string(static_cast<int>(std::ceil(std::max(0.f, hull.current))));
                const float maxWidth = fonts.number.width(max);
                text(paint, fonts.number, left + StatusWidth - maxWidth, y + 20.f, max, Label);
                text(paint, fonts.numberLarge, left + StatusWidth - maxWidth - fonts.numberLarge.width(now) - 2.f, y + 20.f, now, Text);
            }
            y += 28.f;
            const float fraction = hull.present ? hull.fraction() : 0.f;
            const auto lit = fraction <= 0.25f ? Worse : fraction <= 0.5f ? Warn : Text;
            cells(paint, nk_rect(left, y, StatusWidth, 14.f), fraction, 10, lit, HullOff);
            y += 14.f + 14.f;

            for (const auto& ability : view.abilities) {
                float x = left;
                if (!ability.key.empty()) x += keycap(paint, fonts.label, x, y + 8.f, keyName(ability.key), PanelBorder, Text) + 8.f;
                text(paint, fonts.body, x, y + 13.f, ability.name, Text);
                if (ability.active > 0.f) {
                    const auto active = std::format("ON {:.1f}S", ability.active);
                    text(paint, fonts.label, left + StatusWidth - fonts.label.width(active), y + 13.f, active, Warn);
                } else if (ability.remaining <= 0.f) {
                    haloText(paint, fonts.label, left + StatusWidth - fonts.label.width("READY"), y + 13.f, "READY", Cyan);
                } else {
                    const auto wait = std::format("{:.1f}S", ability.remaining);
                    text(paint, fonts.label, left + StatusWidth - fonts.label.width(wait), y + 13.f, wait, Label);
                }
                ticks(paint, nk_rect(left, y + 20.f, StatusWidth, 4.f), ability.readiness, ability.remaining <= 0.f ? Cyan : CyanMid,
                      BarOff);
                y += 34.f;
            }

            rect(paint, nk_rect(left, y, StatusWidth, 2.f), Rule);
            y += 2.f;
            const auto line = [&](const std::string_view name, const std::string& value, const nk_color color) {
                const auto row = nk_rect(left, y, StatusWidth, 24.f);
                textIn(paint, fonts.label, row, name, Label);
                textIn(paint, fonts.number, row, value, color, Align::Right);
                y += 24.f;
                rect(paint, nk_rect(left, y, StatusWidth, 2.f), {12, 31, 38, 255});
                y += 2.f;
            };
            line("SCORE", std::to_string(view.stats.score), Text);
            line("SCRAP", std::to_string(view.scrap), Cyan);
            line("KILLS", std::to_string(view.stats.kills), Text);
            line("BEST", std::to_string(view.bestScore), TextDim);
        }

        // ---- bottom centre: the last message, for a few seconds ----
        if (!view.loadoutOpen && !message.empty() && messageAge < MessageSeconds) {
            backedText(paint, fonts.body, size.x / 2.f, size.y - Margin - fonts.body.cap - 12.f, message, TextDim);
        }
        nk_end(ctx);
    }

    // ---- item cards ----

    float Ui::itemCardHeight(const inventory::ItemInfo& info, const inventory::Turret* turret) const {
        const float inner = CardWidth - 2.f * CardPadding;
        float height = CardPadding + CardIcon + 10.f;
        if (!info.description.empty()) {
            height += static_cast<float>(wrap(fonts.small, info.description, inner).size()) * std::round(fonts.small.cap * 2.f) + 10.f;
        }
        height += 2.f + 6.f + static_cast<float>(info.stats.size()) * CardRow + 6.f;
        if (turret) {
            const auto perRow = std::max<std::size_t>(1, static_cast<std::size_t>((inner + 4.f) / (CardSpell + 4.f)));
            const auto count = turret->getSpells().size();
            const auto rows = (count + perRow - 1) / perRow;
            height += 18.f + static_cast<float>(rows) * (CardSpell + 4.f);
        }
        return height + CardPadding - 6.f;
    }

    void Ui::itemCard(const char* name, const sf::Vector2f position, const inventory::ItemInfo& info, const sf::Sprite* icon,
                      const inventory::Turret* turret) {
        const auto size = windowSize();
        const float height = itemCardHeight(info, turret);
        const float x = std::round(std::clamp(position.x, 6.f, std::max(6.f, size.x - CardWidth - 6.f)));
        const float y = std::round(std::clamp(position.y, 6.f, std::max(6.f, size.y - height - 6.f)));
        const auto bounds = nk_rect(x, y, CardWidth, height);
        nk_window_set_bounds(ctx, name, bounds);
        if (nk_begin(ctx, name, bounds, NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
            auto* paint = canvas();
            nk_push_scissor(paint, bounds); // all of it, padding included
            const auto kind = draw::kindOf(info.kind);
            const auto colors = colorsOf(kind);
            const auto glass = dither();
            frame(paint, bounds, colors.line, PanelFill, 4.f, 2.f, &glass);

            const float inner = CardWidth - 2.f * CardPadding;
            float cx = x + CardPadding;
            float cy = y + CardPadding;
            const auto iconBox = nk_rect(cx, cy, CardIcon, CardIcon);
            frame(paint, iconBox, colors.line, colors.fill, 2.f);
            if (icon) sprite(paint, inset(iconBox, 4.f), *icon);
            text(paint, fonts.numberLarge, cx + CardIcon + 10.f, cy + 22.f, info.name, kind == Kind::Turret ? Cyan : colors.line);
            text(paint, fonts.label, cx + CardIcon + 10.f, cy + 38.f, nameOf(kind), Label);
            cy += CardIcon + 10.f;

            if (!info.description.empty()) {
                const float lineGap = std::round(fonts.small.cap * 2.f);
                for (const auto& line : wrap(fonts.small, info.description, inner)) {
                    text(paint, fonts.small, cx, cy + std::round((lineGap + fonts.small.cap) / 2.f), line, TextDim);
                    cy += lineGap;
                }
                cy += 10.f;
            }

            rect(paint, nk_rect(cx, cy, inner, 2.f), Rule);
            cy += 2.f + 6.f;
            for (const auto& [statName, value] : info.stats) {
                const auto row = nk_rect(cx, cy, inner, CardRow);
                textIn(paint, fonts.label, row, upper(statName), Label);
                textIn(paint, fonts.number, row, value, Text, Align::Right);
                cy += CardRow;
            }
            cy += 6.f;

            if (turret) {
                text(paint, fonts.label, cx, cy + 12.f, "FIRES IN THIS ORDER", Label);
                cy += 18.f;
                const auto perRow = std::max<std::size_t>(1, static_cast<std::size_t>((inner + 4.f) / (CardSpell + 4.f)));
                const auto& spells = turret->getSpells();
                for (std::size_t i = 0; i < spells.size(); ++i) {
                    const auto box = nk_rect(cx + static_cast<float>(i % perRow) * (CardSpell + 4.f),
                                             cy + static_cast<float>(i / perRow) * (CardSpell + 4.f), CardSpell, CardSpell);
                    const auto& slot = spells[i];
                    if (!slot) {
                        dashed(paint, box, SlotEmpty);
                        continue;
                    }
                    const auto spellColors = colorsOf(kindOf(*slot));
                    frame(paint, box, spellColors.line, spellColors.fill, 1.f);
                    if (const auto* spellIcon = slot->getIcon()) sprite(paint, inset(box, 3.f), *spellIcon);
                }
            }
        }
        nk_end(ctx);
        // in front of the other windows
        nk_window_set_focus(ctx, name);
    }

    void Ui::pickupPrompt(const PickupPromptView& view) {
        const auto label = view.label.empty() ? std::string("it") : view.label;
        const auto line = view.room ? "Pick up " + label : "No room for " + label + " - throw something out";
        const float keyWidth = view.room ? fonts.labelBold.width("E") + 10.f + 8.f : 0.f;
        const float width = keyWidth + fonts.body.width(line) + 16.f;
        const auto strip = nk_rect(std::round(view.center.x - width / 2.f), std::round(view.center.y - 52.f), std::round(width), 24.f);
        if (beginLayer("Prompt", true)) {
            auto* paint = canvas();
            rect(paint, strip, {3, 6, 10, 220});
            float x = strip.x + 8.f;
            if (view.room) x += keycap(paint, fonts.labelBold, x, strip.y + 12.f, "E", Cyan, Ink) + 8.f;
            text(paint, fonts.body, x, baselineIn(fonts.body, strip), line, view.room ? Text : Worse);
        }
        nk_end(ctx);

        // its card beside the prompt, as when hovering it in the loadout: to the right,
        // unless that runs off the screen or over the shop
        const auto size = windowSize();
        sf::Vector2f position{strip.x + strip.w + 8.f, strip.y};
        const sf::FloatRect right{position, {CardWidth, 200.f}};
        const bool overShop = loadoutState.blocker && loadoutState.blocker->findIntersection(right).has_value();
        if (position.x + CardWidth > size.x - 6.f || overShop) position.x = strip.x - 8.f - CardWidth;
        if (view.spell) {
            itemCard("PickupCard", position, inventory::describe(*view.spell), view.spell->getIcon(), nullptr);
        } else if (view.turret) {
            itemCard("PickupCard", position, inventory::describe(*view.turret), view.turret->getIcon(), view.turret);
        }
    }

    // ---- the shop ----

    sf::FloatRect Ui::shopBounds() const {
        const auto size = windowSize();
        // as tall as its rows; under the status column when the window has the room
        const float height = 220.f + 48.f * static_cast<float>(shopOffers);
        const float y = std::max(Margin, std::min(std::max((size.y - height) / 2.f, 236.f), size.y - height - Margin));
        return {{std::round(size.x - ShopWidth - Margin), std::round(y)}, {ShopWidth, height}};
    }

    std::optional<ShopChoice> Ui::shop(const ShopView& view) {
        std::optional<ShopChoice> choice;
        shopOffers = view.offers.size();
        const auto area = shopBounds();
        const auto bounds = nk_rect(area.position.x, area.position.y, area.size.x, area.size.y);
        if (beginPanel("Shop", bounds, Look::Glass)) {
            nk_layout_row_dynamic(ctx, 26.f, 1);
            if (const auto place = cell(); place.valid) {
                haloText(canvas(), fonts.numberLarge, place.rect.x, baselineIn(fonts.numberLarge, place.rect), "SHOP", Cyan);
                const auto cleared = std::format("WAVE {} CLEARED", view.wave);
                textIn(canvas(), fonts.label, place.rect, cleared, Label, Align::Right);
            }
            nk_layout_row_dynamic(ctx, 20.f, 1);
            if (const auto place = cell(); place.valid) {
                textIn(canvas(), fonts.label, place.rect, "SCRAP", Label);
                textIn(canvas(), fonts.numberLarge, place.rect, std::to_string(view.scrap), Cyan, Align::Right);
            }
            rule();

            for (std::size_t i = 0; i < view.offers.size(); ++i) {
                const auto& offer = view.offers[i];
                nk_layout_row_template_begin(ctx, 40.f);
                nk_layout_row_template_push_static(ctx, 40.f);
                nk_layout_row_template_push_dynamic(ctx);
                nk_layout_row_template_push_static(ctx, 120.f);
                nk_layout_row_template_end(ctx);
                if (const auto place = cell(); place.valid) {
                    const auto colors = colorsOf(draw::kindOf(offer.kind));
                    frame(canvas(), place.rect, colors.line, colors.fill, 2.f);
                    if (offer.icon) sprite(canvas(), inset(place.rect, 4.f), *offer.icon);
                }
                if (const auto place = cell(); place.valid) {
                    text(canvas(), fonts.small, place.rect.x, place.rect.y + 15.f, offer.name, Text);
                    text(canvas(), fonts.label, place.rect.x, place.rect.y + 34.f, upper(offer.kind), Label);
                }
                const bool blocked = !offer.blocked.empty();
                if (button(blocked ? offer.blocked : std::format("BUY {}", offer.price), ButtonStyle::Primary, !blocked)) {
                    choice = ShopChoice{ShopChoice::Kind::Buy, i};
                }
            }

            nk_layout_row_template_begin(ctx, 40.f);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_push_static(ctx, 120.f);
            nk_layout_row_template_end(ctx);
            label(std::format("Hull repair +{}%", view.repairPercent), fonts.body, Text);
            const bool repairBlocked = !view.repairBlocked.empty();
            if (button(repairBlocked ? view.repairBlocked : std::format("FIX {}", view.repairPrice), ButtonStyle::Secondary,
                       !repairBlocked)) {
                choice = ShopChoice{ShopChoice::Kind::Repair};
            }

            nk_layout_row_dynamic(ctx, 20.f, 1);
            label(view.message, fonts.small, Warn, Align::Center);
            nk_layout_row_dynamic(ctx, 40.f, 2);
            if (button(std::format("REROLL {}", view.rerollPrice), ButtonStyle::Secondary, view.canReroll)) {
                choice = ShopChoice{ShopChoice::Kind::Reroll};
            }
            if (button("NEXT WAVE")) choice = ShopChoice{ShopChoice::Kind::Close};
        }
        endPanel();
        return choice;
    }

    // ---- pause and game over ----

    RunMenuChoice Ui::runMenu(const RunMenuView& view) {
        RunMenuChoice choice = RunMenuChoice::None;
        const auto size = windowSize();
        const sf::Vector2f panel{300.f, view.gameOver ? 400.f : 248.f};
        const auto bounds = nk_rect(std::round((size.x - panel.x) / 2.f), std::round((size.y - panel.y) / 2.f), panel.x, panel.y);
        if (beginPanel("RunMenu", bounds, Look::Glass)) {
            nk_layout_row_dynamic(ctx, 34.f, 1);
            if (const auto place = cell(); place.valid) {
                const auto title = view.gameOver ? "GAME OVER" : "PAUSED";
                const float width = fonts.numberLarge.width(title);
                haloText(canvas(), fonts.numberLarge, place.rect.x + (place.rect.w - width) / 2.f,
                         baselineIn(fonts.numberLarge, place.rect), title, view.gameOver ? Worse : Cyan);
            }
            if (view.gameOver) {
                rule();
                const auto line = [&](const std::string_view name, const std::string& value) {
                    nk_layout_row_dynamic(ctx, 20.f, 1);
                    if (const auto place = cell(); place.valid) {
                        textIn(canvas(), fonts.label, place.rect, name, Label);
                        textIn(canvas(), fonts.number, place.rect, value, Text, Align::Right);
                    }
                };
                line("SCORE", std::to_string(view.stats.score));
                line("KILLS", std::to_string(view.stats.kills));
                line("TIME", formatTime(view.stats.timeSurvived));
                line("WAVE", std::to_string(view.wave));
                nk_layout_row_dynamic(ctx, 20.f, 1);
                label(view.newBestScore ? "NEW BEST SCORE!" : std::format("BEST {}", view.bestScore), fonts.labelBold,
                      view.newBestScore ? Cyan : Label, Align::Center);
                rule();
            }
            spacer(4.f);
            nk_layout_row_dynamic(ctx, 40.f, 1);
            if (!view.gameOver && button("RESUME")) choice = RunMenuChoice::Resume;
            if (button("RESTART", view.gameOver ? ButtonStyle::Primary : ButtonStyle::Secondary)) choice = RunMenuChoice::Restart;
            if (button("MAIN MENU", ButtonStyle::Secondary)) choice = RunMenuChoice::MainMenu;
        }
        endPanel();
        // above everything else, so it gets the clicks
        nk_window_set_focus(ctx, "RunMenu");
        return choice;
    }
}
