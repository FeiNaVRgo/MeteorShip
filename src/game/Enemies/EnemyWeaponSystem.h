#ifndef METEORSHIP_ENEMYWEAPONSYSTEM_H
#define METEORSHIP_ENEMYWEAPONSYSTEM_H

#include <optional>
#include <utility>
#include <vector>

#include "engine/Spatial/ChunkMember.h"
#include "game/Enemies/Enemy.h"
#include "game/Enemies/EnemyWeapons.h"
#include "game/Combat/Health.h"
#include "game/Ship/Player.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/Pace.h"
#include "engine/ECS/World.h"
#include "game/Inventory/InventoryEvents.h"
#include "game/Combat/Queries.h"
#include "engine/Core/Math.h"

namespace ms::enemies {
    // Enemy turrets: counts their cooldowns down, at the enemy's own pace, and fires the shots asked for this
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

            const auto player = combat::livingPlayer(ecs);
            const auto target = player ? combat::positionOf(ecs, *player) : std::nullopt;
            const auto visible = engine::core::visibleArea(world.getCamera());

            shooters.clear();
            recharged.clear();
            ecs.view<Enemy, EnemyWeapons, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [&](const engine::ecs::Entity entity, Enemy&, EnemyWeapons& weapons,
                    const engine::ecs::Transform& transform) {
                    const float pace = engine::ecs::paceOf(ecs, entity);
                    for (std::size_t i = 0; i < weapons.turrets.size(); ++i) {
                        if (weapons.turrets[i].updateCooldown(deltaTime * pace)) recharged.emplace_back(entity, i);
                    }
                    // a destroyed enemy doesn't shoot, nor a frozen one, whatever its script asked for
                    if (pace <= 0.f || combat::isDead(ecs, entity)) {
                        weapons.requested.clear();
                        return;
                    }
                    if (weapons.autoFire && target) autoAim(weapons, transform.getPosition(), *target, visible);
                    if (!weapons.requested.empty()) shooters.push_back(entity);
                });

            // after the view, because shooting and effects create entities
            for (const auto& [entity, turret] : recharged) {
                const auto* weapons = ecs.tryGetComponent<EnemyWeapons>(entity);
                if (!weapons || turret >= weapons->turrets.size()) continue;
                world.raise(inventory::DeckRecharged{.entity = entity, .effects = weapons->turrets[turret].getEffects().get()});
            }
            for (const auto entity : shooters) fireRequested(entity);
        }

        void reset() override {
            shooters.clear();
            recharged.clear();
        }

    private:
        static void autoAim(EnemyWeapons& weapons, const sf::Vector2f position, const sf::Vector2f target,
                            const sf::FloatRect& visible) {
            if (!visible.contains(position)) return;
            const auto toTarget = target - position;
            const float distanceSquared = toTarget.lengthSquared();
            if (distanceSquared <= 0.f || distanceSquared > weapons.range * weapons.range) return;
            weapons.requestAll(engine::core::angleFromDirection(toTarget).asRadians());
        }

        void fireRequested(const engine::ecs::Entity entity) {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            auto* weapons = ecs.tryGetComponent<EnemyWeapons>(entity);
            if (!weapons) return;
            // taken first: a shot's hooks may ask for more, which wait for the next step
            const auto shots = std::exchange(weapons->requested, {});
            for (const auto& [turret, angle] : shots) {
                // looked up again for every shot: shooting adds entities, which may move components
                weapons = ecs.tryGetComponent<EnemyWeapons>(entity);
                const auto origin = combat::positionOf(ecs, entity);
                if (!weapons || !origin) return;
                if (turret < weapons->turrets.size()) weapons->turrets[turret].shoot(world, entity, *origin, angle);
            }
        }
    };
}

#endif //METEORSHIP_ENEMYWEAPONSYSTEM_H
