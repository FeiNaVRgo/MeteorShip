#include "game/UI/Ui.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <format>
#include <string>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "game/UI/Graph/Model.h"

// The HUD's readings, written every frame into the table assets/screens/hud.xml reads;
// scripts/lua/ui/hud.lua turns them into what is shown (UI_SCREENS.md lists them). In a
// file of its own so it compiles with -Og in Debug builds, like the other per-frame Lua glue.

namespace ms::ui {
    using namespace draw;

    namespace {
        constexpr float MessageSeconds = 4.f; // how long showMessage's line stays

        std::string hex(const nk_color color) { return std::format("#{:02x}{:02x}{:02x}{:02x}", color.r, color.g, color.b, color.a); }

        std::string upper(std::string text) {
            for (auto& letter : text) letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
            return text;
        }
    }

    std::optional<sf::FloatRect> Ui::nodeBounds(const graph::Stage::ViewId view, const std::string_view id) const {
        return stage->bounds(view, id);
    }

    sol::table Ui::itemCardModel(sol::state_view lua, const inventory::ItemInfo& info, const sf::Sprite* icon,
                                 const inventory::Turret* turret) {
        const auto kind = draw::kindOf(info.kind);
        const auto colors = draw::colorsOf(kind);
        auto card = lua.create_table();
        card["name"] = info.name;
        card["kind"] = std::string(draw::nameOf(kind));
        card["line"] = hex(colors.line);
        card["fill"] = hex(colors.fill);
        card["title_color"] = hex(kind == draw::Kind::Turret ? draw::Cyan : colors.line);
        if (!info.description.empty()) card["description"] = info.description;
        if (icon) card["picture"] = pictureNumber(icon);
        auto stats = lua.create_table();
        for (const auto& [name, value] : info.stats) stats.add(lua.create_table_with("name", upper(name), "value", value));
        card["stats"] = stats;
        if (turret) {
            // its slots in the order it fires them
            auto spells = lua.create_table();
            for (const auto& slot : turret->getSpells()) {
                if (!slot) {
                    spells.add(lua.create_table_with("empty", true, "slot_style", "empty"));
                    continue;
                }
                const auto spellColors = draw::colorsOf(draw::kindOf(inventory::describe(*slot).kind));
                auto entry = lua.create_table_with("empty", false, "slot_style", "", "line", hex(spellColors.line), "fill", hex(spellColors.fill));
                if (const auto* spellIcon = slot->getIcon()) entry["picture"] = pictureNumber(spellIcon);
                spells.add(entry);
            }
            card["spells"] = spells;
        }
        return card;
    }

    int Ui::pictureNumber(const sf::Sprite* sprite) {
        if (!sprite) return 0;
        // the same number every time: a menu's model is written once, the HUD's every frame
        const auto [found, made] = pictureNumbers.try_emplace(sprite, static_cast<int>(screenSprites.size()) + 1);
        if (made) screenSprites.push_back(sprite);
        return found->second;
    }

    void Ui::hudData(const CombatHudView& view, const sol::table& data) {
        if (!data.valid()) return;
        lua_State* lua = data.lua_state();
        const int top = lua_gettop(lua);
        data.push();
        const graph::TableWriter out(lua, lua_gettop(lua));

        const auto size = windowSize();
        out.number("screen_w", size.x);
        out.number("screen_h", size.y);
        {
            const auto hull = out.table("hull");
            hull.boolean("present", view.hull.present);
            hull.boolean("dead", view.hull.dead);
            hull.number("current", view.hull.current);
            hull.number("max", view.hull.max);
            hull.number("fraction", view.hull.present ? view.hull.fraction() : 0.f);
        }
        {
            // one item per mount, mounted or not
            const auto turrets = out.table("turrets");
            const auto& inventory = view.inventory;
            const auto mounts = inventory.turretMountCount();
            for (std::size_t i = 0; i < mounts; ++i) {
                const auto item = turrets.item(static_cast<int>(i) + 1);
                const auto* turret = inventory.turretAt(i);
                item.boolean("mounted", turret != nullptr);
                if (!turret) {
                    item.clear("icon");
                    continue;
                }
                const auto& stats = turret->getStats();
                item.boolean("manual", turret->getTargetMode() == inventory::TurretTargetMode::Manual);
                item.handle("icon", pictureNumber(turret->getIcon()));
                item.number("mana", stats.manaMax > 0.f ? turret->getMana() / stats.manaMax : 0.f);
                const bool recharging = turret->getRechargeRemaining() > 0.f && stats.rechargeTime > 0.f;
                item.number("recharge", recharging ? std::clamp(turret->getRechargeRemaining() / stats.rechargeTime, 0.f, 1.f) : 0.f);
            }
            turrets.resize(static_cast<int>(mounts));
        }
        {
            int carried = 0;
            for (std::size_t i = 0; i < view.inventory.spellSlotCount(); ++i) {
                if (view.inventory.hasItem({inventory::SlotCollection::SpellInventory, i})) ++carried;
            }
            const auto backpack = out.table("backpack");
            backpack.integer("carried", carried);
            backpack.integer("slots", static_cast<long long>(view.inventory.spellSlotCount()));
        }
        {
            const auto abilities = out.table("abilities");
            int index = 0;
            for (const auto& ability : view.abilities) {
                const auto item = abilities.item(++index);
                item.text("name", ability.name);
                if (ability.key.empty()) item.clear("key");
                else item.text("key", keyName(ability.key));
                item.number("readiness", ability.readiness);
                item.number("remaining", ability.remaining);
                item.number("active", ability.active);
            }
            abilities.resize(index);
        }
        out.integer("wave", view.wave);
        if (view.waveNote.empty()) out.clear("wave_note");
        else out.text("wave_note", view.waveNote);
        out.number("time", view.stats.timeSurvived);
        {
            const auto news = out.table("news");
            int index = 0;
            for (const auto& line : view.news) news.item(++index).text("text", line);
            news.resize(index);
        }
        out.integer("score", view.stats.score);
        out.integer("scrap", view.scrap);
        out.integer("kills", view.stats.kills);
        out.integer("best", view.bestScore);
        out.boolean("loadout_open", view.loadoutOpen);
        // the loadout panel's right edge as it was drawn last, 0 while it isn't there
        const auto& panel = loadoutState.panel;
        out.number("loadout_right", panel.size.x > 0.f ? panel.position.x + panel.size.x : 0.f);
        if (!message.empty() && messageAge < MessageSeconds) out.text("message", message);
        else out.clear("message");
        lua_settop(lua, top);
    }
}
