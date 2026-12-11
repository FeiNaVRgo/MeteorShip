#include "game/UI/Ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

// A run's screens drawn in C++: the pickup prompt, item cards, the shop and the pause /
// game over menu. (The HUD is assets/screens/hud.xml and scripts/lua/ui/hud.lua, fed by
// UiHudData.cpp.)

namespace ms::ui {
    using namespace draw;

    namespace {
        constexpr float Margin = 16.f;
        constexpr float CardWidth = 272.f;
        constexpr float CardPadding = 14.f;
        constexpr float CardRow = 20.f;
        constexpr float CardIcon = 40.f;
        constexpr float CardSpell = 28.f;
        constexpr float ShopWidth = 340.f;

        std::string upper(std::string text) {
            for (auto& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return text;
        }
    }

    Kind Ui::kindOf(const inventory::Spell& spell) {
        auto& kinds = loadoutState.kinds;
        if (const auto found = kinds.find(&spell); found != kinds.end()) return found->second;
        const auto kind = draw::kindOf(inventory::describe(spell).kind);
        kinds.emplace(&spell, kind);
        return kind;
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
