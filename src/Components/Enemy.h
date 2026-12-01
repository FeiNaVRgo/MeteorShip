//
// Created by iformat on 10/20/26.
//

#ifndef METEORSHIP_ENEMY_H
#define METEORSHIP_ENEMY_H

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Components/Damage.h"
#include "ECS/Entity.h"

namespace ms {
    class World;
}

namespace ms::components {
    // What an enemy hook gets (Lua: EnemyContext).
    struct EnemyContext {
        World& world;
        ecs::Entity entity{};                 // the enemy
        ecs::Entity killer = ecs::NullEntity; // on_death: who killed it, when known
        ecs::Entity ship = ecs::NullEntity;   // on_contact: the ship it touched
        // on_damage: the damage about to land (after resistances; the hook may change
        // it, Lua: return a number), its type, a crit?, and who is credited
        float amount = 0.f;
        DamageType damageType = DamageType::Projectile;
        bool critical = false;
        ecs::Entity source = ecs::NullEntity;
    };

    using EnemyHook = std::function<void(EnemyContext&)>;

    // An enemy definition's Lua hooks ("behavior" in its JSON, functions from its
    // "script"). Shared by every enemy of that definition.
    struct EnemyHooks {
        EnemyHook onSpawn;   // once, when it has been made (before its "spawn" effects)
        EnemyHook onDeath;   // when its health runs out, before its drops and "death" effects
        EnemyHook onContact; // once per contact, when it starts touching the ship
        EnemyHook onDamage;  // before damage lands on it, from any source

        using Slot = EnemyHook EnemyHooks::*;
        // every hook by its JSON / Lua name, so the loader can walk them
        static constexpr std::array<std::pair<std::string_view, Slot>, 4> slots{{
            {"on_spawn", &EnemyHooks::onSpawn},
            {"on_death", &EnemyHooks::onDeath},
            {"on_contact", &EnemyHooks::onContact},
            {"on_damage", &EnemyHooks::onDamage},
        }};
    };

    struct Enemy {
        // id of the enemy definition it was made from (loot is looked up by it)
        std::string definitionId;
        // damage dealt to the player on touch (JSON "contact_damage")
        float contactDamage = 10.f;
        // points awarded for the kill (JSON "score")
        int scoreValue = 10;
        // its definition's hooks; null when it has none
        std::shared_ptr<const EnemyHooks> hooks;
    };

    // Runs one of the enemy's hooks, if it has one. The hooks are held while it runs,
    // so the hook may change or remove the enemy's components.
    inline void runEnemyHook(const Enemy& enemy, const EnemyHooks::Slot slot, EnemyContext& context) {
        const auto hooks = enemy.hooks;
        if (hooks && (*hooks).*slot) ((*hooks).*slot)(context);
    }
    inline void runEnemyHook(const Enemy& enemy, const EnemyHooks::Slot slot, EnemyContext&& context) {
        runEnemyHook(enemy, slot, context);
    }
}

#endif //METEORSHIP_ENEMY_H
