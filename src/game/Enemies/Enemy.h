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

#include "engine/ECS/Entity.h"
#include "engine/ECS/ComponentMark.h"

namespace ms::engine {
    class World;
}
namespace ms::enemies {
    // What an enemy hook gets (Lua: EnemyContext).
    struct EnemyContext {
        engine::World& world;
        engine::ecs::Entity entity{};                 // the enemy
        MS_LUA_MAYBE engine::ecs::Entity killer = engine::ecs::NullEntity; // on_death: who killed it, when known
        MS_LUA_MAYBE engine::ecs::Entity ship = engine::ecs::NullEntity;   // on_contact: the ship it touched
    };

    using EnemyHook = std::function<void(EnemyContext&)>;

    // An enemy definition's Lua hooks ("behavior" in its JSON, functions from its
    // "script"). Shared by every enemy of that definition.
    struct EnemyHooks {
        EnemyHook onSpawn;   // once, when it has been made (before its "spawn" effects)
        EnemyHook onDeath;   // when its health runs out, before its drops and "death" effects
        EnemyHook onContact; // once per contact, when it starts touching the ship
        // ("on_damage" is a combat::OnDamage, which the ship and Lua can give anything)

        using Slot = EnemyHook EnemyHooks::*;
        // every hook by its JSON / Lua name, so the loader can walk them
        static constexpr std::array<std::pair<std::string_view, Slot>, 3> slots{{
            {"on_spawn", &EnemyHooks::onSpawn},
            {"on_death", &EnemyHooks::onDeath},
            {"on_contact", &EnemyHooks::onContact},
        }};
    };

    struct MS_COMPONENT Enemy {
        // id of the enemy definition it was made from (loot is looked up by it)
        MS_LUA_HIDDEN std::string definitionId;
        // damage dealt to the player on touch (JSON "contact_damage")
        float contactDamage = 10.f;
        // points awarded for the kill (JSON "score")
        int scoreValue = 10;
        // its definition's hooks; null when it has none
        MS_LUA_HIDDEN std::shared_ptr<const EnemyHooks> hooks;
        // "far_distance": farther than this many screens from the camera (per axis) it
        // counts as left behind; "when_far": "return" brings it back to just off screen
        // (the default, so outrunning a wave doesn't skip it), "remove" deletes it
        MS_LUA_HIDDEN float farDistance = 5.f;
        MS_LUA_HIDDEN bool removeWhenFar = false;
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
