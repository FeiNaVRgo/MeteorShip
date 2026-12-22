#include "game/Screens/Ui.h"

#include <algorithm>
#include <cstddef>
#include <string>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "game/Inventory/Inventory.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Turret.h"
#include "game/Screens/ItemLook.h"
#include "ui/Draw.h"
#include "ui/Graph/Model.h"
#include "ui/Graph/Node.h"

// The HUD's readings, written every frame into the table assets/screens/hud.xml reads;
// scripts/lua/ui/hud.lua turns them into what is shown (UI_SCREENS.md lists them). In a
// file of its own so it compiles with -Og in Debug builds, like the other per-frame Lua glue.

namespace ms::screens {

    namespace {
        constexpr float MessageSeconds = 4.f; // how long showMessage's line stays

        using ui::graph::colorText;
    }

    std::optional<sf::FloatRect> Ui::nodeBounds(const ui::graph::Stage::ViewId view, const std::string_view id) const {
        return stage->bounds(view, id);
    }

    sol::table Ui::itemCardModel(sol::state_view lua, const inventory::ItemInfo& item) {
        const auto colors = colorsOf(item.look);
        auto card = lua.create_table();
        card["name"] = item.name;
        card["kind"] = upper(item.label.empty() ? item.look : item.label);
        if (item.quality) {
            card["quality"] = upper(item.quality->name);
            auto pips = lua.create_table();
            for (int pip = 0; pip < item.quality->rank; ++pip) pips.add(lua.create_table());
            card["pips"] = pips;
        }
        card["line"] = colorText(colors.line);
        card["fill"] = colorText(colors.fill);
        card["title_color"] = colorText(item.titleColor.empty() ? colors.line : look.color(item.titleColor));
        if (!item.description.empty()) card["description"] = item.description;
        if (item.icon) card["picture"] = pictureNumber(item.icon);
        auto stats = lua.create_table();
        for (const auto& [name, value, better] : item.stats) {
            auto line = lua.create_table_with("name", upper(name), "value", value);
            if (better) line["color"] = "better";
            else line["color"] = false; // the stylesheet's
            stats.add(line);
        }
        card["stats"] = stats;
        if (!item.slots) return card;
        auto spells = lua.create_table();
        for (const auto& slot : *item.slots) {
            if (!slot.full) {
                spells.add(lua.create_table_with("empty", true, "slot_style", "empty"));
                continue;
            }
            const auto inside = colorsOf(slot.look);
            auto entry = lua.create_table_with("empty", false, "slot_style", "", "line", colorText(inside.line), "fill", colorText(inside.fill));
            if (slot.icon) entry["picture"] = pictureNumber(slot.icon);
            spells.add(entry);
        }
        card["spells"] = spells;
        return card;
    }

    void Ui::hudData(const CombatHudView& view, const sol::table& data) {
        if (!data.valid()) return;
        lua_State* lua = data.lua_state();
        const int top = lua_gettop(lua);
        data.push();
        const ui::graph::TableWriter out(lua, lua_gettop(lua));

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
            const auto mounts = inventory.slotCount(inventory::ItemKind::Turret);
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
            for (std::size_t i = 0; i < view.inventory.slotCount(inventory::ItemKind::Spell); ++i) {
                if (view.inventory.hasItem({inventory::ItemKind::Spell, i})) ++carried;
            }
            const auto backpack = out.table("backpack");
            backpack.integer("carried", carried);
            backpack.integer("slots", static_cast<long long>(view.inventory.slotCount(inventory::ItemKind::Spell)));
        }
        {
            const auto abilities = out.table("abilities");
            int index = 0;
            for (const auto& ability : view.abilities) {
                const auto item = abilities.item(++index);
                item.text("name", ability.name);
                if (ability.key.empty()) item.clear("key");
                else item.text("key", ui::draw::keyName(ability.key));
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
        // the loadout panel's right edge as it was laid out last, 0 while it isn't there
        out.number("loadout_right", view.loadoutRight);
        if (!message.empty() && messageAge < MessageSeconds) out.text("message", message);
        else out.clear("message");
        lua_settop(lua, top);
    }
}
