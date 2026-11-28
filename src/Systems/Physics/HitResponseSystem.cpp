#include "HitResponseSystem.h"

#include <algorithm>

#include "Components/Damage.h"
#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/Player.h"
#include "Components/Projectile.h"
#include "ECS/World.h"
#include "Events/EventSignalFactory.h"
#include "Systems/Projectiles/ProjectileSpawner.h"

namespace ms::systems {
    namespace {
        bool sameFaction(
            ecs::ECS& ecs,
            const ecs::Entity first,
            const ecs::Entity second) {
            return (ecs.hasComponent<components::Player>(first) &&
                    ecs.hasComponent<components::Player>(second)) ||
                   (ecs.hasComponent<components::Enemy>(first) &&
                    ecs.hasComponent<components::Enemy>(second));
        }

        bool canProjectileHit(
            ecs::ECS& ecs,
            const components::Projectile& projectile,
            const ecs::Entity targetEntity) {
            const bool ownerAlive = ecs.isEntityAlive(projectile.owner);
            if (ownerAlive && targetEntity == projectile.owner) {
                return false;
            }
            if (projectile.friendlyFire || !ownerAlive) {
                return true;
            }
            return !sameFaction(ecs, projectile.owner, targetEntity);
        }

        void applyProjectileDamage(
            ecs::ECS& ecs,
            const ecs::Entity projectileEntity,
            const ecs::Entity targetEntity) {
            if (!ecs.hasComponent<components::DamageAmount>(projectileEntity) ||
                !ecs.hasComponent<components::Health>(targetEntity)) {
                return;
            }
            auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);
            // hits are reported every step while overlapping; piercing projectiles
            // would otherwise deal damage every frame they pass through a target
            if (!projectile.damagedEntities.insert(targetEntity).second) {
                return;
            }
            auto& health = ecs.getComponent<components::Health>(targetEntity);
            if (health.dead) {
                return;
            }
            health.lastAttacker = projectile.owner;
            health.applyDamage(ecs.getComponent<components::DamageAmount>(projectileEntity).amount);
        }

        void handleProjectileHit(
            World& world,
            const ecs::Entity projectileEntity,
            const ecs::Entity targetEntity,
            const sf::Vector2f hitNormal) {
            auto& ecs = world.getECS();
            auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);
            if (projectile.penetrating && !projectile.piercing &&
                !projectile.hitEntities.insert(targetEntity).second) {
                return;
            }

            applyProjectileDamage(ecs, projectileEntity, targetEntity);

            const auto modifierHooks = projectile.modifierHooks;
            const bool survivesHit = projectile.piercing || projectile.penetrating;
            const auto triggerType = projectile.triggerType;
            inventory::ModifierContext context{
                .world = world,
                .projectileEntity = projectileEntity,
                .targetEntity = targetEntity,
                .hitNormal = hitNormal,
                .deltaTime = 0.f
            };
            if (triggerType == inventory::TriggerType::Collision ||
                triggerType == inventory::TriggerType::Timer) {
                releaseProjectilePayload(world, projectileEntity);
            }

            for (const auto& hook : modifierHooks) {
                if (hook.onCollision) {
                    hook.onCollision(context);
                }
            }
            if (survivesHit || !ecs.isEntityAlive(projectileEntity) ||
                !ecs.hasComponent<components::Projectile>(projectileEntity)) {
                return;
            }

            for (const auto& hook : modifierHooks) {
                if (hook.onDeath) {
                    hook.onDeath(context);
                }
            }
            if (ecs.isEntityAlive(projectileEntity)) {
                ecs.destroyEntity(projectileEntity);
            }
        }
    }

    HitResponseSystem::HitResponseSystem(utility::EventHandling& eventHandler) {
        hitDetectedConnection =
            utility::EventSignalFactory::createEventSignal<Event::HitDetected>(
                eventHandler,
                [this](const Event::HitDetected& event) { handleHitDetected(event); });
    }

    std::uint64_t HitResponseSystem::pairKey(const ecs::Entity first, const ecs::Entity second) {
        const auto low = std::min(first, second);
        const auto high = std::max(first, second);
        return (static_cast<std::uint64_t>(low) << 32) | high;
    }

    void HitResponseSystem::update(float) {
        // runs once per step after HitSystem; this step's hits are handled when the
        // scene drains the event queue at the end of the step
        previousContacts = std::move(currentContacts);
        currentContacts.clear();
    }

    void HitResponseSystem::reset() {
        previousContacts.clear();
        currentContacts.clear();
    }

    void HitResponseSystem::handleHitDetected(const Event::HitDetected& event) {
        auto& ecs = getWorld().getECS();
        const auto first = event.first;
        const auto second = event.second;
        if (!ecs.isEntityAlive(first) || !ecs.isEntityAlive(second)) {
            return;
        }
        // Overlaps are reported every step. Only the first step of a contact counts,
        // so knockback and on_collision hooks fire once per contact at any frame rate.
        const auto key = pairKey(first, second);
        currentContacts.insert(key);
        if (previousContacts.contains(key)) {
            return;
        }

        const bool firstIsProjectile = ecs.hasComponent<components::Projectile>(first);
        const bool secondIsProjectile = ecs.hasComponent<components::Projectile>(second);
        if (firstIsProjectile == secondIsProjectile) {
            return;
        }

        const auto projectileEntity = firstIsProjectile ? first : second;
        const auto targetEntity = firstIsProjectile ? second : first;
        const auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);
        if (!canProjectileHit(ecs, projectile, targetEntity)) {
            return;
        }

        handleProjectileHit(
            getWorld(),
            projectileEntity,
            targetEntity,
            {});
    }
}
