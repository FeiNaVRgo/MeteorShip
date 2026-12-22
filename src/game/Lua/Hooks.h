#ifndef METEORSHIP_HOOKS_H
#define METEORSHIP_HOOKS_H

// The hooks that more than one place makes from a Lua function (luaHook), so what a script
// answers means the same everywhere:
//   on_collision  "keep" (the projectile survives the hit) or "destroy" (it ends here)
//   can_hit       true or false: whether it may hit the target
//   on_damage     a number: the damage to deal (or take) instead, for spells, enemies and ships
//   on_explode    false: skip the built-in blast damage
//   on_release    a number: the angle (radians) to release the payload around
// Returning nothing leaves things as they are. Any other answer is logged once.

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "engine/Scripting/LuaHook.h"
#include "game/Combat/Damage.h"
#include "game/Inventory/Spell.h"

namespace ms::lua {
    // true for "keep", false for "destroy", nullopt for no answer (nothing, or a call that
    // failed). Anything else is logged once and counts as no answer.
    [[nodiscard]] inline std::optional<bool> collisionAnswer(const engine::scripting::LuaAnswer& answer) {
        if (answer.nothing()) return std::nullopt;
        if (answer.type() == sol::type::string) {
            const auto word = answer.as<std::string>();
            if (word == "keep") return true;
            if (word == "destroy") return false;
        }
        answer.mustReturn("\"keep\", \"destroy\" or nothing; the spell's stats decide");
        return std::nullopt;
    }

    // "on_damage" of an enemy, a ship or a pilot, or given to ecs:set_on_damage: it may return
    // the damage to take instead (and a pilot's or an item's "on_deal_damage", that to deal)
    template<typename Function>
    [[nodiscard]] auto damageHook(Function function, std::string what) {
        return engine::scripting::luaHook(
            std::move(function), std::move(what),
            [](const engine::scripting::LuaAnswer& answer, combat::DamageContext& context) {
                if (const auto amount = answer.number()) context.amount = std::max(0.f, *amount);
            });
    }

    // A spell's function for one of its hooks; what it answers goes into the context.
    template<typename Function>
    [[nodiscard]] inventory::ModifierFunc spellHook(const inventory::ProjectileModifierHook::Slot slot, Function function,
                                                    std::string what) {
        using Hook = inventory::ProjectileModifierHook;
        using inventory::ModifierContext;
        using engine::scripting::LuaAnswer;
        const auto reading = [&](auto read) -> inventory::ModifierFunc {
            return engine::scripting::luaHook(std::move(function), std::move(what), read);
        };
        if (slot == &Hook::onCollision) {
            return reading([](const LuaAnswer& answer, ModifierContext& context) {
                if (const auto survives = collisionAnswer(answer)) context.survives = *survives;
            });
        }
        if (slot == &Hook::canHit) {
            return reading([](const LuaAnswer& answer, ModifierContext& context) {
                if (const auto allowed = answer.boolean()) context.allowed = *allowed;
            });
        }
        if (slot == &Hook::onDamage) {
            return reading([](const LuaAnswer& answer, ModifierContext& context) {
                if (const auto amount = answer.number()) context.amount = std::max(0.f, *amount);
            });
        }
        if (slot == &Hook::onExplode) {
            return reading([](const LuaAnswer& answer, ModifierContext& context) {
                if (const auto explodes = answer.boolean()) context.explodes = *explodes;
            });
        }
        if (slot == &Hook::onRelease) {
            return reading([](const LuaAnswer& answer, ModifierContext& context) {
                if (const auto angle = answer.number()) context.releaseAngle = *angle;
            });
        }
        return reading(engine::scripting::IgnoreAnswer{}); // on_init, on_update and on_death only run
    }
}

#endif //METEORSHIP_HOOKS_H