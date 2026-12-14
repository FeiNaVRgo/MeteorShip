#ifndef METEORSHIP_PROJECTILE_H
#define METEORSHIP_PROJECTILE_H

#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "engine/ECS/Team.h"
#include "engine/ECS/Entity.h"
#include "game/Inventory/Spell.h"
#include "engine/Core/Timing.h"
#include "engine/ECS/ComponentMark.h"

namespace ms::combat {
    // Noita's Piercing Shot (https://noita.wiki.gg/wiki/Piercing_Shot): once a piercing
    // shot has flown this many steps it hurts everyone, its shooter too
    inline constexpr int PiercingFriendlyFireSteps = 5;

    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_projectile_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.lua = &lua_projectile_helpers) Projectile {
        engine::ecs::Entity owner = engine::ecs::NullEntity;
        // side of whoever fired it; same-team targets are not hit unless friendlyFire
        MS_LUA_HIDDEN engine::ecs::Team team = engine::ecs::Team::Neutral;
        float lifeTime = 1.f; //seconds
        float age = 0.f;
        float speedMultiplier = 1.f;
        bool friendlyFire = false;
        bool piercing = false;
        bool penetrating = false;
        bool pendingRemoval = false;
        // s: how soon a piercing shot hurts a target it is still inside again; 0 = every step
        float damageEvery = 0.f;
        inventory::TriggerType triggerType = inventory::TriggerType::None;
        inventory::SpellFormation payloadFormation;
        float timer = 0.f;
        // shared with every other projectile from the same cast; never edited in place
        MS_LUA_HIDDEN inventory::SharedList<inventory::ShootableSpell> payload;
        MS_LUA_HIDDEN inventory::SharedList<inventory::ProjectileModifierHook> modifierHooks;
        MS_LUA_HIDDEN std::unordered_set<engine::ecs::Entity> hitEntities;
        // each target it has hurt, and its age when it last did
        MS_LUA_HIDDEN std::unordered_map<engine::ecs::Entity, float> damagedEntities;

        // A piercing shot's friendly fire: from its 5th step on it may hit anyone, its
        // shooter included. (Ages are sums of steps, so the comparison allows half a
        // step for rounding.)
        [[nodiscard]] bool piercingFriendlyFire() const {
            return piercing && age + engine::core::SimulationStep / 2.f >=
                                   static_cast<float>(PiercingFriendlyFireSteps) * engine::core::SimulationStep;
        }

        // Whether its damage may land on target now, and if so, notes that it did. A
        // target takes a projectile's damage once. A piercing one hurts it again every
        // step it stays inside (Noita), but no sooner than damageEvery after the last time,
        // and never twice in one step (a direct hit and its own blast).
        bool claimDamage(const engine::ecs::Entity target) {
            const auto [last, first] = damagedEntities.try_emplace(target, age);
            if (first) return true;
            const float since = age - last->second;
            if (!piercing || since <= 0.f || since + engine::core::SimulationStep / 2.f < damageEvery) return false;
            last->second = age;
            return true;
        }
    };
}

#endif //METEORSHIP_PROJECTILE_H
