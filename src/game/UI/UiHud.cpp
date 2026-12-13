#include "game/UI/Ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

// Item cards drawn in C++, for the TAB loadout until it is a view. (The HUD, the shop,
// pause, the pickup prompt and the run report are views in assets/screens.)

namespace ms::ui {
    using namespace draw;

    namespace {
        constexpr float CardWidth = 272.f;
        constexpr float CardPadding = 14.f;
        constexpr float CardRow = 20.f;
        constexpr float CardIcon = 40.f;
        constexpr float CardSpell = 28.f;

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
}
