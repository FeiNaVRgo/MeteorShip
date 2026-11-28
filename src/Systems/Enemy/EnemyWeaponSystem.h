#ifndef METEORSHIP_ENEMYWEAPONSYSTEM_H
#define METEORSHIP_ENEMYWEAPONSYSTEM_H

#include <cstddef>
#include <optional>
#include <vector>

#include "Components/Enemy.h"
#include "Components/EnemyWeapons.h"
#include "Components/Health.h"
#include "Components/Player.h"
#include "Components/Transform.h"
#include "ECS/ECS.h"
#include "ECS/World.h"
#include "Utility/UtiFuncs.h"

namespace ms::systems {
    // Enemies with turrets shoot at the player when they are on screen and within
    // their fire range. Shooting from off screen would feel unfair, so they don't.
    class EnemyWeaponSystem : public ecs::System {
        struct Shot {
            ecs::Entity owner;
            std::size_t turretIndex;
            sf::Vector2f origin;
            float aimAngleRadians;
        };
        std::vector<Shot> shots;

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();

            std::optional<sf::Vector2f> target;
            ecs.view<components::Player, components::Transform>().each(
                [&ecs, &target](const ecs::Entity entity, components::Player&,
                                const components::Transform& transform) {
                    if (const auto* health = ecs.tryGetComponent<components::Health>(entity);
                        health && health->dead) {
                        return;
                    }
                    target = transform.getPosition();
                });

            const auto& camera = world.getCamera();
            const sf::FloatRect visible(camera.getCenter() - camera.getSize() / 2.f, camera.getSize());

            shots.clear();
            ecs.view<components::Enemy, components::EnemyWeapons, components::Transform>().each(
                [this, deltaTime, &target, &visible](const ecs::Entity entity, components::Enemy&,
                                                     components::EnemyWeapons& weapons,
                                                     const components::Transform& transform) {
                    for (auto& turret : weapons.turrets) turret.updateCooldown(deltaTime);
                    if (!target) return;
                    const auto position = transform.getPosition();
                    if (!visible.contains(position)) return;
                    const auto toTarget = *target - position;
                    const float distanceSquared = toTarget.lengthSquared();
                    if (distanceSquared <= 0.f || distanceSquared > weapons.range * weapons.range) return;
                    const float angle = utility::angleFromDirection(toTarget).asRadians();
                    for (std::size_t i = 0; i < weapons.turrets.size(); ++i) {
                        if (weapons.turrets[i].readyToShoot()) shots.push_back({entity, i, position, angle});
                    }
                });

            // fired after the view, because shooting creates projectile entities
            for (const auto& [owner, turretIndex, origin, angle] : shots) {
                auto* weapons = ecs.tryGetComponent<components::EnemyWeapons>(owner);
                if (!weapons || turretIndex >= weapons->turrets.size()) continue;
                weapons->turrets[turretIndex].shoot(world, owner, origin, angle);
            }
        }

        void reset() override { shots.clear(); }
    };
}

#endif //METEORSHIP_ENEMYWEAPONSYSTEM_H
