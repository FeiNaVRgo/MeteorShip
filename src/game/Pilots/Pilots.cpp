#include "game/Pilots/Pilots.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "engine/ECS/ECS.h"
#include "engine/Scripting/LuaHook.h"
#include "engine/Core/Log.h"
#include "game/Ship/Abilities.h"
#include "game/Ship/Controls.h"
#include "game/Ship/Player.h"
#include "game/Ship/Traits.h"
#include "game/Lua/TraitHooks.h"
#include "game/Pilots/PilotStats.h"

namespace ms::pilots {
    namespace {
        using Key = sf::Keyboard::Key;

        std::string text(const sol::table& table, const char* key, std::string fallback = {}) {
            const sol::object value = table[key];
            return value.get_type() == sol::type::string ? value.as<std::string>() : std::move(fallback);
        }

        float number(const sol::table& table, const char* key, const float fallback) {
            const sol::object value = table[key];
            return value.get_type() == sol::type::number ? value.as<float>() : fallback;
        }

        std::vector<std::string> ids(const sol::object& list) {
            std::vector<std::string> result;
            if (list.get_type() != sol::type::table) return result;
            const sol::table table = list.as<sol::table>();
            for (std::size_t index = 1; index <= table.size(); ++index) {
                const sol::object item = table[index];
                if (item.get_type() == sol::type::string) result.push_back(item.as<std::string>());
            }
            return result;
        }

        // what a pilot's ability is used with: the key it names (a key or mouse button name,
        // "LShift", "l_shift", "MouseRight", or a sf.Keyboard.Key value), else the
        // player's control for its place; neither (logged once) for a name or number that
        // is no key
        void abilityKey(PilotAbilityInfo& info, const sol::object& key, const std::size_t index, const std::string& where) {
            if (key.get_type() == sol::type::number) {
                const int value = key.as<int>();
                if (value >= 0 && value < static_cast<int>(sf::Keyboard::KeyCount)) {
                    info.key = engine::input::Input{static_cast<Key>(value)};
                    return;
                }
            } else if (key.get_type() == sol::type::string) {
                if (const auto found = engine::input::parseInput(key.as<std::string>())) {
                    info.key = found;
                    return;
                }
            } else {
                info.action = ship::abilityAction(index);
                return;
            }
            engine::log::writeOnce<engine::log::Level::Warn>(
                where + " key", "{}: no key '{}'; it can't be used", where,
                key.get_type() == sol::type::string ? key.as<std::string>() : std::to_string(key.as<int>()));
        }

        // the abilities in the pilot's list, each with the table it was read from
        std::vector<std::pair<PilotAbilityInfo, sol::table>> readAbilities(const sol::table& pilot, const std::string& id) {
            std::vector<std::pair<PilotAbilityInfo, sol::table>> result;
            const sol::object list = pilot["abilities"];
            if (list.get_type() != sol::type::table) return result;
            const sol::table abilities = list.as<sol::table>();
            for (std::size_t index = 1; index <= abilities.size(); ++index) {
                const sol::object item = abilities[index];
                // pilots.define checked the rest; a table changed after that is skipped
                if (item.get_type() != sol::type::table) continue;
                const sol::table ability = item.as<sol::table>();
                PilotAbilityInfo info{.name = text(ability, "name"),
                                      .key = {},
                                      .cooldown = std::max(0.f, number(ability, "cooldown", 0.f)),
                                      .duration = std::max(0.f, number(ability, "duration", 0.f))};
                if (info.name.empty()) continue;
                abilityKey(info, ability["key"], index - 1, "pilot '" + id + "' ability '" + info.name + "'");
                result.emplace_back(std::move(info), ability);
            }
            return result;
        }

        // the pilot's function under `key`, if it has one
        sol::optional<sol::protected_function> hook(const sol::table& table, const char* key) {
            const sol::object value = table[key];
            if (value.get_type() != sol::type::function) return sol::nullopt;
            return value.as<sol::protected_function>();
        }
    }

    sol::optional<sol::table> pilotTable(sol::state_view lua, const std::string_view id) {
        const sol::optional<sol::table> kinds = lua["pilots"]["kinds"];
        if (!kinds) return sol::nullopt;
        const sol::object pilot = (*kinds)[std::string(id)];
        if (pilot.get_type() != sol::type::table) return sol::nullopt;
        return pilot.as<sol::table>();
    }

    std::optional<PilotInfo> readPilot(sol::state_view lua, const std::string_view id) {
        const auto table = pilotTable(lua, id);
        if (!table) return std::nullopt;
        PilotInfo pilot;
        pilot.id = std::string(id);
        pilot.name = text(*table, "name", pilot.id);
        pilot.description = text(*table, "description");
        pilot.ship = text(*table, "ship", std::string(DefaultShip));
        pilot.portrait = text(*table, "portrait");
        pilot.locked = text(*table, "locked");

        if (const sol::object stats = (*table)["stats"]; stats.get_type() == sol::type::table) {
            const sol::table values = stats.as<sol::table>();
            for (const auto& stat : ship::ShipStatList) {
                pilot.stats.*stat.value = std::max(0.f, number(values, std::string(stat.name).c_str(), 1.f));
            }
        }

        for (auto& [ability, _] : readAbilities(*table, pilot.id)) pilot.abilities.push_back(std::move(ability));

        if (const sol::object loadout = (*table)["loadout"]; loadout.get_type() == sol::type::table) {
            const sol::table kit = loadout.as<sol::table>();
            auto& listed = pilot.loadout.emplace();
            for (const auto kind : inventory::AllItemKinds) listed[kind] = ids(kit[inventory::pluralOf(kind)]);
        }
        return pilot;
    }

    std::vector<PilotInfo> listPilots(sol::state_view lua) {
        std::vector<PilotInfo> result;
        const sol::optional<sol::table> order = lua["pilots"]["order"];
        if (!order) return result;
        for (std::size_t index = 1; index <= order->size(); ++index) {
            const sol::object id = (*order)[index];
            if (id.get_type() != sol::type::string) continue;
            if (auto pilot = readPilot(lua, id.as<std::string>())) result.push_back(std::move(*pilot));
        }
        return result;
    }

    void attachPilot(engine::ecs::ECS& ecs, sol::state_view lua, const engine::ecs::Entity ship, const std::string_view id) {
        using engine::scripting::LuaAnswer;
        using engine::scripting::luaHook;
        const auto table = pilotTable(lua, id);
        const auto info = readPilot(lua, id);
        if (!table || !info) return;
        const std::string where = "pilot '" + info->id + "'";

        ship::Trait trait{.stats = info->stats};
        // the run-long ones are its PilotStats, where a script can change them: not here as well
        ecs.addComponent<PilotStats>(ship, PilotStats{.damage = std::exchange(trait.stats.damage, 1.f),
                                                      .fireRate = std::exchange(trait.stats.fireRate, 1.f),
                                                      .manaRecharge = std::exchange(trait.stats.manaRecharge, 1.f),
                                                      .scrapGain = std::exchange(trait.stats.scrapGain, 1.f)});

        for (auto& [ability, abilityTable] : readAbilities(*table, info->id)) {
            if (!ability.usable()) continue; // nothing to use it with
            const auto use = hook(abilityTable, "use");
            if (!use) continue;
            const std::string what = where + " ability '" + ability.name + "'";
            ship::Ability part{.name = ability.name, .key = ability.key, .action = ability.action,
                               .cooldown = ability.cooldown, .duration = ability.duration};
            part.use = lua::abilityUse(*use, what);
            if (const auto end = hook(abilityTable, "on_end")) part.end = lua::abilityEnd(*end, what + " on_end");
            trait.abilities.push_back(std::move(part));
        }

        if (const auto onStart = hook(*table, "on_start")) trait.onGain = luaHook(*onStart, where + " on_start");
        for (const auto& name : lua::traitHookNames()) {
            if (name == "on_gain") continue; // a pilot's is on_start
            if (const auto function = hook(*table, name.c_str())) {
                (void)lua::setTraitHook(trait, name, *function, where + " " + name);
            }
        }
        ship::setPilotTrait(ecs, ship, {"pilot:" + info->id, std::make_shared<const ship::Trait>(std::move(trait))});

        if (const auto controller = hook(*table, "controller")) {
            if (auto* player = ecs.tryGetComponent<ship::Player>(ship)) {
                player->controller = luaHook(*controller, where + " controller", &LuaAnswer::ran);
            }
        }
    }
}
