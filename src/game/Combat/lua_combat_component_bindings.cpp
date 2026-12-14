// the combat components' Lua helpers (named in their marks: Projectile.h, Damage.h)
#include "engine/Scripting/sol_optional_compat.h"

#include <stdexcept>

#include <sol/sol.hpp>

#include "engine/Scripting/LuaComponent.h"
#include "game/Combat/Damage.h"
#include "game/Combat/Projectile.h"
#include "game/Inventory/Spell.h"

namespace ms::combat {
    // payload, modifier hooks and the entities it hit or damaged, by index and by entity
    void lua_projectile_helpers(engine::scripting::LuaComponent& type) {
        type.method("payload_count", [](const Projectile& value) { return value.payload.size(); });
        type.method("get_payload", [](const Projectile& value, const std::size_t index) -> inventory::ShootableSpell {
            if (index >= value.payload.size()) throw std::out_of_range("projectile payload index out of range");
            return value.payload[index];
        });
        type.method("add_payload", [](Projectile& value, const inventory::ShootableSpell& payload) { value.payload.push_back(payload); });
        type.method("modifier_hook_count", [](const Projectile& value) { return value.modifierHooks.size(); });
        type.method("get_modifier_hook", [](const Projectile& value, const std::size_t index) -> inventory::ProjectileModifierHook {
            if (index >= value.modifierHooks.size()) throw std::out_of_range("projectile modifier hook index out of range");
            return value.modifierHooks[index];
        });
        type.method("add_modifier_hook", [](Projectile& value, const inventory::ProjectileModifierHook& hook) {
            value.modifierHooks.push_back(hook);
        });
        type.method("has_hit_entity", [](const Projectile& value, const engine::ecs::Entity entity) { return value.hitEntities.contains(entity); });
        type.method("mark_hit_entity", [](Projectile& value, const engine::ecs::Entity entity) { value.hitEntities.insert(entity); });
        type.method("clear_hit_entities", [](Projectile& value) { value.hitEntities.clear(); });
        // each target takes a projectile's damage once (a piercing one: every step it is
        // inside); clear it to let a kept (bouncing, returning) projectile hurt the same
        // target again
        type.method("has_damaged_entity", [](const Projectile& value, const engine::ecs::Entity entity) {
            return value.damagedEntities.contains(entity);
        });
        type.method("clear_damaged_entities", [](Projectile& value) { value.damagedEntities.clear(); });
    }

    // DamageAmount.DamageType: the ComponentDamageType enum (made by lua_inventory_bind)
    void lua_damage_amount_helpers(engine::scripting::LuaComponent& type) {
        type.type()["DamageType"] = type.lua().get<sol::object>("ComponentDamageType");
    }
}
