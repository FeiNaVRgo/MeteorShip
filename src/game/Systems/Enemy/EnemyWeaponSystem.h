#ifndef METEORSHIP_ENEMYWEAPONSYSTEM_H
#define METEORSHIP_ENEMYWEAPONSYSTEM_H

#include <optional>
#include <utility>
#include <vector>

#include "engine/Components/ChunkMember.h"
#include "game/Components/Enemy.h"
#include "game/Components/EnemyWeapons.h"
#include "game/Components/Health.h"
#include "game/Components/Player.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Queries.h"
#include "engine/Utility/Math.h"

namespace ms::systems {
    // Enemy turrets: counts their cooldowns down, and fires the shots asked for this
    // step (EnemyWeapons::requestShot, from behavior trees and Lua).
    //
    // Auto fire (EnemyWeapons::autoFire, the default) asks for those shots itself:
    // every ready turret at the player while the enemy is on screen and within its
    // fire range. Shooting from off screen would feel unfair, so it doesn't. Scripted
    // shots have no such limit; the script decides.
    class EnemyWeaponSystem : public engine::ecs::System {
        std::vector<engine::ecs::Entity> shooters;
        std::vector<std::pair<engine::ecs::Entity, std::size_t>> recharged; // enemy, turret

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();

            const auto player = livingPlayer(ecs);
            const auto target = player ? positionOf(ecs, *player) : std::nullopt;
            const auto visible = engine::utility::visibleArea(world.getCamera());

            shooters.clear();
            recharged.clear();
            ecs.view<components::Enemy, components::EnemyWeapons, engine::components::Transform>(engine::ecs::exclude<engine::components::Dormant>).each(
                [&](const engine::ecs::Entity entity, components::Enemy&, components::EnemyWeapons& weapons,
                    const engine::components::Transform& transform) {
                    for (std::size_t i = 0; i < weapons.turrets.size(); ++i) {
                        if (weapons.turrets[i].updateCooldown(deltaTime)) recharged.emplace_back(entity, i);
                    }
                    // a destroyed enemy doesn't shoot, whatever its script asked for
                    if (isDead(ecs, entity)) {
                        weapons.requested.clear();
                        return;
                    }
                    if (weapons.autoFire && target) autoAim(weapons, transform.getPosition(), *target, visible);
                    if (!weapons.requested.empty()) shooters.push_back(entity);
                });

            // after the view, because shooting and effects create entities
            for (const auto& [entity, turret] : recharged) {
                const auto* weapons = ecs.tryGetComponent<components::EnemyWeapons>(entity);
                if (!weapons || turret >= weapons->turrets.size()) continue;
                triggerAction(world, "recharge", entity, std::nullopt,
                              {.effects = weapons->turrets[turret].getEffects()});
            }
            for (const auto entity : shooters) fireRequested(entity);
        }

        void reset() override {
            shooters.clear();
            recharged.clear();
        }

    private:
        static void autoAim(components::EnemyWeapons& weapons, const sf::Vector2f position, const sf::Vector2f target,
                            const sf::FloatRect& visible) {
            if (!visible.contains(position)) return;
            const auto toTarget = target - position;
            const float distanceSquared = toTarget.lengthSquared();
            if (distanceSquared <= 0.f || distanceSquared > weapons.range * weapons.range) return;
            weapons.requestAll(engine::utility::angleFromDirection(toTarget).asRadians());
        }

        void fireRequested(const engine::ecs::Entity entity) {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            auto* weapons = ecs.tryGetComponent<components::EnemyWeapons>(entity);
            if (!weapons) return;
            // taken first: a shot's hooks may ask for more, which wait for the next step
            const auto shots = std::exchange(weapons->requested, {});
            for (const auto& [turret, angle] : shots) {
                // looked up again for every shot: shooting adds entities, which may move components
                weapons = ecs.tryGetComponent<components::EnemyWeapons>(entity);
                const auto origin = positionOf(ecs, entity);
                if (!weapons || !origin) return;
                if (turret < weapons->turrets.size()) weapons->turrets[turret].shoot(world, entity, *origin, angle);
            }
        }
    };
}

#endif //METEORSHIP_ENEMYWEAPONSYSTEM_H
