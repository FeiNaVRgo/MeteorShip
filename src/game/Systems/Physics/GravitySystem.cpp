#include "game/Systems/Physics/GravitySystem.h"

#include <algorithm>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "game/Components/ActionEffects.h"
#include "game/Components/Enemy.h"
#include "game/Components/Health.h"
#include "game/Components/Pickup.h"
#include "game/Components/Player.h"
#include "game/Components/Projectile.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Health/Damage.h"
#include "game/Systems/Queries.h"

namespace ms::systems {
    void GravitySystem::update(const float deltaTime) {
        auto& ecs = getWorld().getECS();
        wells.clear();
        ecs.view<components::GravityWell, engine::components::Transform>(engine::ecs::exclude<engine::components::Dormant>)
            .each([&](const engine::ecs::Entity entity, const components::GravityWell& well,
                      const engine::components::Transform& transform) {
                if (well.reach <= 0.f) return;
                wells.push_back({entity, transform.getPosition(), well, ecs.hasComponent<components::Horizon>(entity)});
            });
        if (wells.empty()) return;

        // a pull for everything that can move, collecting what crossed a horizon: making it
        // swallowed runs actions and damage, which must not happen while the view walks
        swallowed.clear();
        ecs.view<engine::components::Rigidbody, engine::components::Transform>(engine::ecs::exclude<engine::components::Dormant>)
            .each([&](const engine::ecs::Entity entity, engine::components::Rigidbody& body,
                      const engine::components::Transform& transform) {
                if (ecs.hasComponent<components::GravityWell>(entity)) return;
                const sf::Vector2f position = transform.getPosition();
                for (const auto& [wellEntity, center, well, swallows] : wells) {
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
        ecs.view<components::Pickup, engine::components::Transform>(engine::ecs::exclude<engine::components::Dormant>)
            .each([&](const engine::ecs::Entity entity, const components::Pickup& pickup,
                      const engine::components::Transform& transform) {
                if (pickup.taken || ecs.hasComponent<engine::components::Rigidbody>(entity)) return;
                const sf::Vector2f position = transform.getPosition();
                for (const auto& [wellEntity, center, well, swallows] : wells) {
                    if (swallows && (center - position).lengthSquared() < well.radius * well.radius) {
                        swallowed.push_back({entity, wellEntity, position});
                        break;
                    }
                }
            });
        for (const auto& meal : swallowed) swallow(meal);
        swallowed.clear();
    }

    void GravitySystem::swallow(const Swallowed& meal) {
        auto& world = getWorld();
        auto& ecs = world.getECS();
        const auto entity = meal.entity;
        // an earlier one's effects or death may have taken it already
        if (!ecs.isEntityAlive(entity) || isDead(ecs, entity)) return;
        if (const auto* projectile = ecs.tryGetComponent<components::Projectile>(entity); projectile && projectile->pendingRemoval) {
            return;
        }

        ActionDetails details{.source = meal.hole};
        if (const auto* own = ecs.tryGetComponent<components::ActionEffects>(meal.hole)) details.effects = own->table;
        triggerAction(world, "swallow", entity, meal.position, details);
        if (!ecs.isEntityAlive(entity)) return;

        // ships and enemies die as they would to anything else, so the score, loot, game
        // over and their "death" all happen as usual; a rock just goes, without breaking up
        const bool fights = ecs.hasComponent<components::Player>(entity) || ecs.hasComponent<components::Enemy>(entity);
        if (auto* health = ecs.tryGetComponent<components::Health>(entity); health && fights) {
            health->invulnerableFor = 0.f; // a hit a moment ago saves nothing here
            const float amount = std::max(health->current, 0.f) + std::max(health->max, 1.f);
            (void)dealDamage(world, entity, {.amount = amount, .source = meal.hole,
                                             .type = components::DamageType::Gravity, .position = meal.position});
            return;
        }
        if (auto* projectile = ecs.tryGetComponent<components::Projectile>(entity)) projectile->pendingRemoval = true;
        world.queueRemoval(entity);
    }
}
