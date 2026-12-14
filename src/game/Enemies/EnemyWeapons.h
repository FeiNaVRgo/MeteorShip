#ifndef METEORSHIP_ENEMYWEAPONS_H
#define METEORSHIP_ENEMYWEAPONS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "game/Inventory/Turret.h"
#include "engine/ECS/ComponentMark.h"

namespace ms::enemies {
    // Turrets an enemy fires (enemy JSON "turrets"). Each enemy has its own copies, so
    // cooldowns and mana are per enemy.
    //
    // Who decides when to shoot: with autoFire (the default) EnemyWeaponSystem fires
    // every ready turret at the player while the enemy is on screen and within range.
    // Behavior trees and Lua can fire too, at any angle, through requestShot (Lua:
    // ecs:get_enemy_weapons(e):fire(i, angle)); set autoFire off ("auto_fire": false)
    // to leave all of it to them. Requested shots are fired by EnemyWeaponSystem later
    // in the same step, so a behavior node never creates entities in the middle of
    // another system's loop.
    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_enemy_weapons_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.lua = &lua_enemy_weapons_helpers) EnemyWeapons {
        struct Shot {
            std::size_t turret; // index into turrets
            float angle;        // radians
        };

        MS_LUA_HIDDEN std::vector<inventory::Turret> turrets;
        float range = 320.f;   // px; auto fire only shoots when the player is this close
        bool autoFire = true;  // "auto_fire": EnemyWeaponSystem aims and fires by itself
        MS_LUA_HIDDEN std::vector<Shot> requested; // asked for since the last EnemyWeaponSystem update

        [[nodiscard]] bool isRequested(const std::size_t turret) const {
            return std::ranges::any_of(requested, [turret](const Shot& shot) { return shot.turret == turret; });
        }

        // the turret exists, is off cooldown and has no shot waiting
        [[nodiscard]] bool ready(const std::size_t turret) const {
            return turret < turrets.size() && turrets[turret].readyToShoot() && !isRequested(turret);
        }

        // Asks for one shot of the turret at `angle` (radians). False, and nothing
        // queued, when the turret isn't ready() or the angle isn't a number.
        bool requestShot(const std::size_t turret, const float angle) {
            if (!std::isfinite(angle) || !ready(turret)) return false;
            requested.push_back({turret, angle});
            return true;
        }

        // requestShot for every ready turret; how many were queued
        std::size_t requestAll(const float angle) {
            std::size_t queued = 0;
            for (std::size_t turret = 0; turret < turrets.size(); ++turret) {
                if (requestShot(turret, angle)) ++queued;
            }
            return queued;
        }
    };
}

#endif //METEORSHIP_ENEMYWEAPONS_H
