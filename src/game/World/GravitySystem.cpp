#include "game/World/GravitySystem.h"

#include <algorithm>

#include "engine/Spatial/ChunkMember.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "game/Drawing/ActionEffects.h"
#include "game/Enemies/Enemy.h"
#include "game/Combat/Health.h"
#include "game/Inventory/Pickup.h"
#include "game/Ship/Player.h"
#include "game/Combat/Projectile.h"
#include "game/World/WorldEvents.h"
#include "game/Drawing/Actions.h"
#include "game/Combat/DealDamage.h"
#include "game/Combat/Queries.h"

namespace ms::world {
    void GravitySystem::update(const float deltaTime) {
        auto& ecs = getWorld().getECS();
        wells.clear();
        ecs.view<GravityWell, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>)
            .each([&](const engine::ecs::Entity entity, const GravityWell& well,
                      const engine::ecs::Transform& transform) {
                if (well.reach <= 0.f) return;
                wells.push_back({entity, transform.getPosition(), well, ecs.hasComponent<Horizon>(entity)});
            });
        if (wells.empty()) return;

        // a pull for everything that can move, collecting what crossed a horizon: making it
        // swallowed runs actions and damage, which must not happen while the view walks
        swallowed.clear();
        ecs.view<engine::physics::Rigidbody, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>)
            .each([&](const engine::ecs::Entity entity, engine::physics::Rigidbody& body,
                      const engine::ecs::Transform& transform) {
                if (ecs.hasComponent<GravityWell>(entity)) return;
                const sf::Vector2f position = transform.getPosition();
                const bool isEnemy = ecs.hasComponent<enemies::Enemy>(entity);
                for (const auto& [wellEntity, center, well, swallows] : wells) {
                    if (well.enemiesOnly && !isEnemy) continue;
                    const sf::Vector2f towards = center - position;
                    const float distance = towards.length();
                    if (distance >= well.reach) continue;
                    if (swallows && distance < well.radius) {
                        swallowed.push_back({entity, wellEntity, position});
                        break;
                    }
                    if (distance > 0.f) body.velocity += towards / distance * well.pullAt(distance) * deltaTime;
                }
            });
        // loot and scrap don't move by themselves, but a horizon still takes them
        ecs.view<inventory::Pickup, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>)
            .each([&](const engine::ecs::Entity entity, const inventory::Pickup& pickup,
                      const engine::ecs::Transform& transform) {
                if (pickup.taken || ecs.hasComponent<engine::physics::Rigidbody>(entity)) return;
                const sf::Vector2f position = transform.getPosition();
                for (const auto& [wellEntity, center, well, swallows] : wells) {
                    if (swallows && !well.enemiesOnly && (center - position).lengthSquared() < well.radius * well.radius) {
                        swallowed.push_back({entity, wellEntity, position});
                        break;
                    }
                }
            });
        for (const auto& meal : swallowed) swallow(meal);
        swallowed.clear();
    }

    void GravitySystem::swallow(const Meal& meal) {
        auto& world = getWorld();
        auto& ecs = world.getECS();
        const auto entity = meal.entity;
        // an earlier one's effects or death may have taken it already
        if (!ecs.isEntityAlive(entity) || combat::isDead(ecs, entity)) return;
        if (const auto* projectile = ecs.tryGetComponent<combat::Projectile>(entity); projectile && projectile->pendingRemoval) {
            return;
        }

        // the hole's own "swallow" effects first
        const auto* own = ecs.tryGetComponent<drawing::ActionEffects>(meal.hole);
        world.raise(Swallowed{.entity = entity, .hole = meal.hole, .position = meal.position,
                              .effects = own ? own->table.get() : nullptr});
        if (!ecs.isEntityAlive(entity)) return;

        // ships and enemies die as they would to anything else, so the score, loot, game
        // over and their "death" all happen as usual; a rock just goes, without breaking up
        const bool fights = ecs.hasComponent<ship::Player>(entity) || ecs.hasComponent<enemies::Enemy>(entity);
        if (auto* health = ecs.tryGetComponent<combat::Health>(entity); health && fights) {
            health->invulnerableFor = 0.f; // a hit a moment ago saves nothing here
            const float amount = std::max(health->current, 0.f) + std::max(health->max, 1.f);
            (void)combat::dealDamage(world, entity, {.amount = amount, .source = meal.hole,
                                             .type = combat::DamageType::Gravity, .position = meal.position});
            return;
        }
        if (auto* projectile = ecs.tryGetComponent<combat::Projectile>(entity)) projectile->pendingRemoval = true;
        world.queueRemoval(entity);
    }
}
