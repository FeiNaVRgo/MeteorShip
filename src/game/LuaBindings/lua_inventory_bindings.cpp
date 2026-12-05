// lua_inventory_bind: see lua_game_bindings.h
#include "game/LuaBindings/lua_game_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <string>
#include <stdexcept>

#include <sol/sol.hpp>

#include "game/Components/Damage.h"
#include "engine/ECS/World.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "engine/LuaBindings/lua_reflection.h"
#include "game/Scripting/HookAnswer.h"
#include "engine/Scripting/LuaCall.h"

namespace ms::scripting {
    void lua_inventory_bind(sol::state& lua) {
        using namespace components;
        engine::scripting::bind_reflected_enum<DamageType>(lua, "ComponentDamageType");
        engine::scripting::bind_reflected_enum<inventory::TriggerType>(lua, "ProjectileTriggerType");
        engine::scripting::bind_reflected_enum<inventory::FormationType>(lua, "SpellFormationType");

        engine::scripting::new_reflected_usertype<DamageAmount>(lua, "DamageAmount", sol::constructors<sol::types<>>());
        lua["DamageAmount"]["DamageType"] = lua.get<sol::object>("ComponentDamageType");

        auto projectileStats = engine::scripting::new_reflected_usertype_snake_case<inventory::ProjectileStats>(
            lua, "ProjectileStats", sol::constructors<sol::types<>>());
        lua["ProjectileStats"]["TriggerType"] = lua.get<sol::object>("ProjectileTriggerType");

        auto spellFormation = engine::scripting::new_reflected_usertype_snake_case<inventory::SpellFormation>(
            lua, "SpellFormation",
            sol::constructors<sol::types<>, sol::types<inventory::FormationType>,
                              sol::types<inventory::FormationType, float>>());
        spellFormation["calculate_angles"] = [](const inventory::SpellFormation& formation, std::size_t count, float baseAngle) {
                return sol::as_table(formation.calculateAngles(count, baseAngle));
            };
        lua["SpellFormation"]["FormationType"] = lua.get<sol::object>("SpellFormationType");

        auto hookType = lua.new_usertype<inventory::ProjectileModifierHook>("ProjectileModifierHook",
                                                                            sol::constructors<sol::types<>>());
        // hook:set_on_init(fn), set_on_update, set_on_collision, set_on_death
        for (const auto& [hookName, slot] : inventory::ProjectileModifierHook::slots) {
            hookType["set_" + std::string(hookName)] =
                [slot, slotName = hookName, what = std::string(hookName) + " hook"](
                    inventory::ProjectileModifierHook& hook, sol::protected_function callback) {
                    hook.*slot = [callback = std::move(callback), slotName, what](
                                     inventory::ModifierContext& context) mutable {
                        const auto result = callback(context);
                        // some hooks answer (on_collision: keep / destroy, on_damage: an amount...)
                        if (engine::scripting::checkLuaResult(result, what)) applyHookAnswer(slotName, result, context, what);
                    };
                };
        }
        engine::scripting::bind_reflected_methods(hookType);

        lua.new_usertype<inventory::Spell>("Spell",
            sol::constructors<sol::types<>>(),
            "name", sol::property(&inventory::Spell::getName),
            "stats", sol::property([](inventory::Spell& spell) -> inventory::ProjectileStats& {
                return spell.getStats();
            }),
            "is_modifier", &inventory::Spell::isModifier,
            "is_multicast", &inventory::Spell::isMulticast,
            "is_projectile", &inventory::Spell::isProjectile,
            "is_utility", &inventory::Spell::isUtility,
            "has_trigger", &inventory::Spell::hasTrigger);
        lua.new_usertype<inventory::ShootableSpell>("ShootableSpell",
            sol::constructors<sol::types<>>(),
            "spell", &inventory::ShootableSpell::spell,
            "final_stats", &inventory::ShootableSpell::finalStats,
            "payload_formation", &inventory::ShootableSpell::payloadFormation,
            "payload_count", [](const inventory::ShootableSpell& value) { return value.payload.size(); },
            // payloads are shared between projectiles, so scripts get a copy
            "get_payload", [](const inventory::ShootableSpell& value, std::size_t index) -> inventory::ShootableSpell {
                if (index >= value.payload.size()) throw std::out_of_range("spell payload index out of range");
                return value.payload[index];
            },
            "add_payload", [](inventory::ShootableSpell& value, const inventory::ShootableSpell& payload) {
                value.payload.push_back(payload);
            });

        lua.new_usertype<inventory::ModifierContext>("ModifierContext", sol::no_constructor,
            "world", sol::property([](inventory::ModifierContext& context) -> engine::World& { return context.world; }),
            "projectile_entity", &inventory::ModifierContext::projectileEntity,
            // nil when there is no target (spawn, update, expiry)
            "target_entity", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.targetEntity;
            }),
            "hit_normal", &inventory::ModifierContext::hitNormal,
            "delta_time", &inventory::ModifierContext::deltaTime,
            // on collision: whether the projectile survives so far (return "keep" / "destroy" to change it)
            "survives", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.survives;
            }),
            // can_hit: what the team rules say (return true / false to change it)
            "allowed", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.allowed;
            }),
            // on_damage: the damage about to land (return a number to change it), its type, a crit?
            "amount", sol::readonly_property([](const inventory::ModifierContext& context) { return context.amount; }),
            "damage_type", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.damageType;
            }),
            "critical", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.critical;
            }),
            // on_explode: the blast's reach in px (return false to deal its damage yourself)
            "radius", sol::readonly_property([](const inventory::ModifierContext& context) { return context.radius; }),
            // on_release: the heading its payload would leave around (return an angle to change it)
            "release_angle", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.releaseAngle;
            }));
        // what a utility spell's function receives when the spell is cast
        lua.new_usertype<inventory::CastContext>("CastContext", sol::no_constructor,
            "world", sol::property([](inventory::CastContext& context) -> engine::World& { return context.world; }),
            "owner", sol::readonly_property([](const inventory::CastContext& context) { return context.owner; }),
            "origin", sol::readonly_property([](const inventory::CastContext& context) { return context.origin; }),
            "aim_angle", sol::readonly_property([](const inventory::CastContext& context) { return context.aimAngle; }));
        // what a turret's "spread_function" gets for each shot
        lua.new_usertype<inventory::SpreadContext>("SpreadContext", sol::no_constructor,
            "world", sol::property([](inventory::SpreadContext& context) -> engine::World& { return context.world; }),
            "owner", sol::readonly_property([](const inventory::SpreadContext& context) { return context.owner; }),
            "aim_angle", sol::readonly_property([](const inventory::SpreadContext& context) { return context.aimAngle; }),
            "spread", sol::readonly_property([](const inventory::SpreadContext& context) {
                return context.spreadDegrees;
            }),
            "index", sol::readonly_property([](const inventory::SpreadContext& context) { return context.index; }),
            "count", sol::readonly_property([](const inventory::SpreadContext& context) { return context.count; }),
            "shot_number", sol::readonly_property([](const inventory::SpreadContext& context) {
                return context.shotNumber;
            }));
        // what a turret's "target" function gets
        lua.new_usertype<inventory::TargetContext>("TargetContext", sol::no_constructor,
            "world", sol::property([](inventory::TargetContext& context) -> engine::World& { return context.world; }),
            "owner", sol::readonly_property([](const inventory::TargetContext& context) { return context.owner; }),
            "origin", sol::readonly_property([](const inventory::TargetContext& context) { return context.origin; }));
    }
}
