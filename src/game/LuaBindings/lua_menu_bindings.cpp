// lua_menu_bind: see lua_menu_bindings.h
#include "game/LuaBindings/lua_menu_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include <sol/sol.hpp>

#include "game/Game.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/PilotCards.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Saves/Stats.h"
#include "game/SceneLogic/Saves/Unlocks.h"
#include "game/Scripting/Pilots.h"
#include "game/Scripting/Unlocks.h"
#include "game/UI/Ui.h"
#include "game/UI/UiDraw.h"

namespace ms::scripting {
    namespace {
        namespace saves = scene_logic::saves;

        std::string hex(const nk_color color) { return std::format("#{:02x}{:02x}{:02x}{:02x}", color.r, color.g, color.b, color.a); }
        std::string hex(const sf::Color color) { return std::format("#{:02x}{:02x}{:02x}{:02x}", color.r, color.g, color.b, color.a); }

        // a save file's place from Lua's number (from 1); -1 when there is none such
        int place(const int number) { return number >= 1 && number <= saves::ProfileCount ? number - 1 : -1; }
        int slotOf(const int number) { return number >= 1 && number <= saves::SlotCount ? number - 1 : -1; }

        sol::table pilotCard(sol::state_view lua, const scene_logic::PilotCardData& card) {
            auto table = lua.create_table();
            table["id"] = card.pilot.id;
            table["name"] = card.pilot.name;
            table["description"] = card.pilot.description;
            table["file_number"] = ui::draw::fileNumber(card.pilot.id);
            if (!card.portrait.empty()) table["portrait"] = card.portrait;
            if (!card.ship.empty()) table["ship"] = card.ship;
            table["ship_tint"] = hex(card.shipTint);
            table["ship_name"] = card.shipName;
            auto numbers = lua.create_table();
            for (const auto& number : card.shipNumbers) numbers.add(lua.create_table_with("name", number.name, "value", number.value));
            table["ship_numbers"] = numbers;
            auto stats = lua.create_table();
            for (const auto& stat : card.stats) stats.add(lua.create_table_with("name", stat.name, "percent", stat.percent));
            table["stats"] = stats;
            auto abilities = lua.create_table();
            for (const auto& ability : card.abilities) {
                auto entry = lua.create_table_with("name", ability.name, "detail", ability.detail);
                if (!ability.key.empty()) entry["key"] = ui::draw::keyName(ability.key);
                abilities.add(entry);
            }
            table["abilities"] = abilities;
            table["kit"] = card.kit;
            table["locked"] = card.locked;
            table["locked_hint"] = card.pilot.locked;
            return table;
        }

        // what an item's card shows (the card view, item_card.xml)
        sol::table itemCard(sol::state_view lua, ui::Ui& ui, const inventory::ItemInfo& info, const sf::Sprite* icon,
                            const inventory::Turret* turret) {
            const auto kind = ui::draw::kindOf(info.kind);
            const auto colors = ui::draw::colorsOf(kind);
            auto table = lua.create_table();
            table["name"] = info.name;
            table["kind"] = std::string(ui::draw::nameOf(kind));
            table["line"] = hex(colors.line);
            table["fill"] = hex(colors.fill);
            table["title_color"] = hex(kind == ui::draw::Kind::Turret ? ui::draw::Cyan : colors.line);
            table["description"] = info.description;
            if (icon) table["picture"] = ui.pictureNumber(icon);
            auto stats = lua.create_table();
            for (const auto& [name, value] : info.stats) stats.add(lua.create_table_with("name", name, "value", value));
            table["stats"] = stats;
            if (turret) {
                auto spells = lua.create_table();
                for (const auto& slot : turret->getSpells()) {
                    if (!slot) {
                        spells.add(lua.create_table_with("empty", true));
                        continue;
                    }
                    const auto spellColors = ui::draw::colorsOf(ui::draw::kindOf(inventory::describe(*slot).kind));
                    auto entry = lua.create_table_with("empty", false, "line", hex(spellColors.line), "fill", hex(spellColors.fill));
                    if (const auto* spellIcon = slot->getIcon()) entry["picture"] = ui.pictureNumber(spellIcon);
                    spells.add(entry);
                }
                table["spells"] = spells;
            }
            return table;
        }
    }

    void lua_menu_bind(sol::state& lua, Game& game) {
        auto saveFiles = lua.create_named_table("saves");
        saveFiles["count"] = saves::ProfileCount;
        saveFiles["slots"] = saves::SlotCount;
        saveFiles.set_function("reload", [&game] { game.getProfiles().load(); });
        saveFiles.set_function("file", [&game](const int number, sol::this_state state) -> sol::object {
            const auto* profile = game.getProfiles().get(place(number));
            if (!profile) return sol::make_object(state, sol::lua_nil);
            int runs = 0;
            for (const auto& slot : profile->slots) runs += slot ? 1 : 0;
            sol::state_view view(state);
            return view.create_table_with("name", profile->name, "created", profile->created, "best_score", profile->bestScore,
                                          "best_wave", profile->bestWave, "runs_started", profile->runsStarted, "runs_lost",
                                          profile->runsLost, "play_time", profile->playTime, "runs", runs);
        });
        saveFiles.set_function("create", [&game](const int number) {
            if (place(number) >= 0) (void)game.getProfiles().create(place(number));
        });
        saveFiles.set_function("erase", [&game](const int number) {
            if (place(number) >= 0) game.getProfiles().erase(place(number));
        });
        saveFiles.set_function("select", [&game](const int number) { game.getProfiles().select(place(number)); });
        saveFiles.set_function("selected", [&game]() -> sol::optional<int> {
            const int index = game.getProfiles().selected();
            if (index < 0) return sol::nullopt;
            return index + 1;
        });
        saveFiles.set_function("rename", [&game](const int number, const std::string& name) {
            auto* profile = game.getProfiles().get(place(number));
            if (!profile || name.empty() || name == profile->name) return;
            profile->name = name.substr(0, 32);
            (void)game.getProfiles().save(place(number));
        });
        saveFiles.set_function("run", [&game](const int number, const int slot, sol::this_state state) -> sol::object {
            const auto* profile = game.getProfiles().get(place(number));
            if (!profile || slotOf(slot) < 0) return sol::make_object(state, sol::lua_nil);
            const auto& summary = profile->slots[static_cast<std::size_t>(slotOf(slot))];
            if (!summary) return sol::make_object(state, sol::lua_nil);
            sol::state_view view(state);
            return view.create_table_with("pilot", summary->pilot, "pilot_name", summary->pilotName, "saved_at", summary->savedAt,
                                          "wave", summary->wave, "score", summary->score, "time", summary->time);
        });
        saveFiles.set_function("abandon", [&game](const int number, const int slot) {
            auto& profiles = game.getProfiles();
            auto* profile = profiles.get(place(number));
            if (!profile || slotOf(slot) < 0) return;
            // given up: counted, and its slot emptied (which writes the save file)
            if (profile->slots[static_cast<std::size_t>(slotOf(slot))]) saves::addCounter(profile->counters, saves::counter::RunsAbandoned);
            profiles.eraseRun(place(number), slotOf(slot));
        });

        sol::table pilotTable = lua["pilots"].get_or_create<sol::table>();
        pilotTable.set_function("cards", [&game](const sol::optional<int> number, sol::this_state state) {
            const int index = number ? place(*number) : -1;
            auto& profiles = game.getProfiles();
            // what the save file has earned by now is unlocked before the cards say otherwise
            if (profiles.get(index)) (void)checkUnlocks(game.getScripts().state(), profiles, index);
            sol::state_view view(state);
            auto cards = view.create_table();
            for (auto& pilot : listPilots(game.getScripts().state())) {
                cards.add(pilotCard(view, scene_logic::describePilot(game, std::move(pilot), index)));
            }
            return cards;
        });

        auto collection = lua.create_named_table("collection");
        collection.set_function("list", [&game](const sol::optional<int> number, sol::this_state state) {
            const int index = number ? place(*number) : -1;
            auto& profiles = game.getProfiles();
            if (profiles.get(index)) (void)checkUnlocks(game.getScripts().state(), profiles, index);
            const auto* profile = profiles.get(index);
            const auto stateOf = [&](const std::string_view kind, const std::string& id, const std::string_view hint) -> std::string {
                if (!saves::isAvailable(profile, kind, id, hint)) return "locked";
                return profile && saves::hasFound(*profile, kind, id) ? "found" : "unlocked";
            };
            sol::state_view view(state);
            auto& ui = game.getUi();
            auto result = view.create_table();

            auto pilots = view.create_table();
            for (auto& pilot : listPilots(game.getScripts().state())) {
                const auto card = scene_logic::describePilot(game, pilot, index);
                const auto look = card.portrait.empty() ? card.ship : card.portrait;
                const auto status = stateOf(saves::PilotKind, pilot.id, pilot.locked);
                auto entry = view.create_table_with("name", pilot.name, "state", status, "detail",
                                                    status == "locked" ? pilot.locked : pilot.description);
                entry["picture"] = look;
                entry["tint"] = card.portrait.empty() ? hex(card.shipTint) : std::string("#ffffffff");
                entry["card"] = pilotCard(view, card);
                pilots.add(entry);
            }
            result["pilots"] = pilots;

            const auto& catalog = game.getCatalog();
            auto turrets = view.create_table();
            for (const auto& id : catalog.getPlayerTurrets()) {
                const auto* turret = catalog.findTurret(id);
                if (!turret) continue;
                const auto hint = catalog.lockedHint(scene_logic::LootDrop::Kind::Turret, id);
                auto entry = view.create_table_with("name", turret->getName(), "state", stateOf(saves::TurretKind, id, hint), "detail",
                                                    std::string(hint));
                entry["item"] = itemCard(view, ui, inventory::describe(*turret), turret->getIcon(), turret);
                turrets.add(entry);
            }
            result["turrets"] = turrets;

            auto spells = view.create_table();
            for (const auto& id : catalog.getPlayerSpells()) {
                const auto* spell = catalog.findSpell(id);
                if (!spell) continue;
                const auto hint = catalog.lockedHint(scene_logic::LootDrop::Kind::Spell, id);
                auto entry = view.create_table_with("name", spell->getName(), "state", stateOf(saves::SpellKind, id, hint), "detail",
                                                    std::string(hint));
                entry["item"] = itemCard(view, ui, inventory::describe(*spell), spell->getIcon(), nullptr);
                spells.add(entry);
            }
            result["spells"] = spells;
            return result;
        });
    }
}
