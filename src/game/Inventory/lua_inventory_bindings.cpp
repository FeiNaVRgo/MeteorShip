// lua_inventory_bind: see lua_inventory_bindings.h
#include "game/Inventory/lua_inventory_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <string>
#include <stdexcept>

#include <sol/sol.hpp>

#include "game/Combat/Damage.h"
#include "engine/ECS/World.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "engine/Scripting/LuaBind.h"
#include "game/Lua/HookAnswer.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaValues.h"

namespace ms::inventory {
    void lua_inventory_bind(sol::state& lua) {
        using namespace engine::scripting;
        bind_reflected_enum<combat::DamageType>(lua, "DamageType");
        bind_reflected_enum<inventory::TriggerType>(lua, "TriggerType");
        bind_reflected_enum<inventory::FormationType>(lua, "FormationType");

        bind_struct<inventory::ProjectileStats>(lua, "ProjectileStats", {}, sol::constructors<sol::types<>>());
        bind_struct<inventory::SpellFormation>(lua, "SpellFormation", {},
                                               sol::constructors<sol::types<>, sol::types<inventory::FormationType>,
                                                                 sol::types<inventory::FormationType, float>>())
            .method("calculate_angles", [](const inventory::SpellFormation& formation, std::size_t count, float baseAngle) {
                return sol::as_table(formation.calculateAngles(count, baseAngle));
            });
        lua_value_type<inventory::SpellFormation>(); // Projectile.payload_formation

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
                        if (engine::scripting::checkLuaResult(result, what)) lua::applyHookAnswer(slotName, result, context, what);
                    };
                };
        }
        bind_reflected_methods(hookType);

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

        // what a spell's hooks get (on_init, on_update, on_collision, can_hit, on_damage...);
        // target_entity is nil when there is no target (spawn, update, expiry)
        bind_view<inventory::ModifierContext>(lua, "ModifierContext");
        // what a utility spell's function receives when the spell is cast
        bind_view<inventory::CastContext>(lua, "CastContext");
        // what a turret's "spread_function" gets for each shot
        bind_view<inventory::SpreadContext>(lua, "SpreadContext");
        // what a turret's "target" function gets
        bind_view<inventory::TargetContext>(lua, "TargetContext");
    }
}
