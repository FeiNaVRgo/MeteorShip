// the combat components' Lua helpers: see lua_combat_component_bindings.h
#include "game/Combat/lua_combat_component_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <stdexcept>

#include <sol/sol.hpp>

#include "game/Combat/Damage.h"
#include "game/Combat/Projectile.h"
#include "game/Inventory/Spell.h"

namespace ms::combat {
    void lua_projectile_helpers(sol::usertype<Projectile>& type) {
        type["payload_count"] = [](const Projectile& value) { return value.payload.size(); };
        type["get_payload"] = [](const Projectile& value, const std::size_t index) -> inventory::ShootableSpell {
            if (index >= value.payload.size()) throw std::out_of_range("projectile payload index out of range");
            return value.payload[index];
        };
        type["add_payload"] = [](Projectile& value, const inventory::ShootableSpell& payload) { value.payload.push_back(payload); };
        type["modifier_hook_count"] = [](const Projectile& value) { return value.modifierHooks.size(); };
        type["get_modifier_hook"] = [](const Projectile& value, const std::size_t index) -> inventory::ProjectileModifierHook {
            if (index >= value.modifierHooks.size()) throw std::out_of_range("projectile modifier hook index out of range");
            return value.modifierHooks[index];
        };
        type["add_modifier_hook"] = [](Projectile& value, const inventory::ProjectileModifierHook& hook) {
            value.modifierHooks.push_back(hook);
        };
        type["has_hit_entity"] = [](const Projectile& value, const engine::ecs::Entity entity) { return value.hitEntities.contains(entity); };
        type["mark_hit_entity"] = [](Projectile& value, const engine::ecs::Entity entity) { value.hitEntities.insert(entity); };
        type["clear_hit_entities"] = [](Projectile& value) { value.hitEntities.clear(); };
        // each target takes a projectile's damage once (a piercing one: every step it is
        // inside); clear it to let a kept (bouncing, returning) projectile hurt the same
        // target again
        type["has_damaged_entity"] = [](const Projectile& value, const engine::ecs::Entity entity) {
            return value.damagedEntities.contains(entity);
        };
        type["clear_damaged_entities"] = [](Projectile& value) { value.damagedEntities.clear(); };
    }

    void lua_damage_amount_helpers(sol::state& lua, sol::usertype<DamageAmount>& type) {
        type["DamageType"] = lua.get<sol::object>("ComponentDamageType");
    }
}
