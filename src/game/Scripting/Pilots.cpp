#include "game/Scripting/Pilots.h"

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <utility>

#include "engine/ECS/World.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Reflection.h"
#include "game/Components/Abilities.h"
#include "game/Components/Damage.h"
#include "game/Components/Player.h"
#include "game/Content/Definitions.h"
#include "game/Scripting/HookAnswer.h"

namespace ms::scripting {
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

        // the key a pilot's ability names: a key name ("LShift", "l_shift") or a
        // sf.Keyboard.Key value; the default for its place without one; nullopt (logged
        // once) for a name or number that is no key
        std::optional<Key> abilityKey(const sol::object& key, const std::size_t index, const std::string& where) {
            if (key.get_type() == sol::type::number) {
                const int value = key.as<int>();
                if (value >= 0 && value < static_cast<int>(sf::Keyboard::KeyCount)) return static_cast<Key>(value);
            } else if (key.get_type() == sol::type::string) {
                if (const auto found = engine::utility::enumFromName<Key>(key.as<std::string>())) return found;
            } else {
                return defaultAbilityKey(index);
            }
            engine::logging::writeOnce<engine::logging::Level::Warn>(
                where + " key", "{}: no key '{}'; it can't be used", where,
                key.get_type() == sol::type::string ? key.as<std::string>() : std::to_string(key.as<int>()));
            return std::nullopt;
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
                info.key = abilityKey(ability["key"], index - 1, "pilot '" + id + "' ability '" + info.name + "'");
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

        // calls a pilot's Lua function with its context, which Lua gets by reference
        template<typename Context>
        sol::protected_function_result call(const sol::protected_function& function, Context& context) {
            return function(&context);
        }
    }

    std::optional<Key> defaultAbilityKey(const std::size_t index) {
        constexpr std::array keys{Key::LShift, Key::Space, Key::Q, Key::R};
        return index < keys.size() ? std::optional(keys[index]) : std::nullopt;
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
            const auto stat = [&](const char* key) { return std::max(0.f, number(values, key, 1.f)); };
            pilot.shipStats = {.hull = stat("hull"),
                               .speed = stat("speed"),
                               .handling = stat("handling"),
                               .pickupRange = stat("pickup_range")};
            pilot.stats = {.damage = stat("damage"),
                           .fireRate = stat("fire_rate"),
                           .manaRecharge = stat("mana_recharge"),
                           .scrapGain = stat("scrap_gain")};
        }

        for (auto& [ability, _] : readAbilities(*table, pilot.id)) pilot.abilities.push_back(std::move(ability));

        if (const sol::object loadout = (*table)["loadout"]; loadout.get_type() == sol::type::table) {
            const sol::table kit = loadout.as<sol::table>();
            pilot.turrets = ids(kit["turrets"]);
            pilot.spells = ids(kit["spells"]);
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

    void applyPilotStats(content::ShipDefinition& ship, const PilotShipStats& stats) {
        // a ship always has some hull, or it would be lost before the run starts
        ship.health = std::max(1.f, ship.health * stats.hull);
        ship.handling.thrust *= stats.speed;
        ship.handling.reverseThrust *= stats.speed;
        ship.handling.maxSpeed = std::max(1.f, ship.handling.maxSpeed * stats.speed);
        ship.handling.turnRate *= stats.handling;
        ship.pickups.pickupRadius *= stats.pickupRange;
        ship.pickups.magnetRadius *= stats.pickupRange;
        ship.pickups.interactRadius *= stats.pickupRange;
    }

    void attachPilot(engine::World& world, sol::state_view lua, const engine::ecs::Entity ship, const std::string_view id,
                     const bool runStarts) {
        const auto table = pilotTable(lua, id);
        const auto info = readPilot(lua, id);
        if (!table || !info) return;
        auto& ecs = world.getECS();
        const std::string where = "pilot '" + info->id + "'";

        ecs.addComponent<components::PilotStats>(ship, info->stats);

        components::Abilities abilities;
        for (auto& [ability, abilityTable] : readAbilities(*table, info->id)) {
            if (!ability.key) continue; // nothing to use it with
            const auto use = hook(abilityTable, "use");
            if (!use) continue;
            const std::string what = where + " ability '" + ability.name + "'";
            components::Ability part{.name = ability.name, .key = *ability.key, .cooldown = ability.cooldown,
                                     .duration = ability.duration};
            // false, and only false, says it wasn't used after all
            part.use = [function = *use, what](components::AbilityContext& context) {
                const auto result = call(function, context);
                if (!engine::scripting::checkLuaResult(result, what)) return false;
                return booleanAnswer(result, what).value_or(true);
            };
            if (const auto end = hook(abilityTable, "on_end")) {
                part.end = [function = *end, what = what + " on_end"](components::AbilityContext& context) {
                    (void)engine::scripting::checkLuaResult(call(function, context), what);
                };
            }
            abilities.list.push_back(std::move(part));
        }
        if (!abilities.list.empty()) ecs.addComponent<components::Abilities>(ship, std::move(abilities));

        const auto pilotHook = [&](const char* key) -> std::function<void(components::PilotContext&)> {
            const auto function = hook(*table, key);
            if (!function) return {};
            return [function = *function, what = where + " " + key](components::PilotContext& context) {
                (void)engine::scripting::checkLuaResult(call(function, context), what);
            };
        };
        components::PilotHooks hooks{.onKill = pilotHook("on_kill"), .onWaveStarted = pilotHook("on_wave_started")};
        if (hooks.onKill || hooks.onWaveStarted) ecs.addComponent<components::PilotHooks>(ship, std::move(hooks));

        // its on_damage runs after the ship's own, on what that left: the ship's shield
        // first, then the pilot's knack for taking a hit
        if (const auto onDamage = hook(*table, "on_damage")) {
            const auto* existing = ecs.tryGetComponent<components::OnDamage>(ship);
            auto shipHook = existing ? existing->hook : std::function<void(components::DamageContext&)>{};
            ecs.addComponent<components::OnDamage>(
                ship, components::OnDamage{[shipHook = std::move(shipHook), function = *onDamage,
                                            what = where + " on_damage"](components::DamageContext& context) {
                    if (shipHook) shipHook(context);
                    if (!(context.amount > 0.f)) return;
                    const auto result = call(function, context);
                    if (!engine::scripting::checkLuaResult(result, what)) return;
                    if (const auto amount = numberAnswer(result, what)) context.amount = std::max(0.f, *amount);
                }});
        }

        if (const auto controller = hook(*table, "controller")) {
            if (auto* player = ecs.tryGetComponent<components::Player>(ship)) {
                player->controller = [function = *controller, what = where + " controller"](components::ShipContext& context) {
                    return engine::scripting::checkLuaResult(call(function, context), what);
                };
            }
        }

        if (const auto onStart = hook(*table, "on_start"); onStart && runStarts) {
            components::PilotContext context{.world = world, .ship = ship};
            (void)engine::scripting::checkLuaResult(call(*onStart, context), where + " on_start");
        }
    }
}
