#include "HitResponseSystem.h"

#include <algorithm>

#include "Components/Damage.h"
#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/Player.h"
#include "Components/Projectile.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Events/EventSignalFactory.h"
#include "Systems/Drawing/Effects.h"
#include "Systems/Projectiles/ProjectileSpawner.h"
#include "Utility/Random.h"

namespace ms::systems {
    namespace {
        bool canProjectileHit(
            ecs::ECS& ecs,
            const components::Projectile& projectile,
            const ecs::Entity targetEntity) {
            if (ecs.isEntityAlive(projectile.owner) && targetEntity == projectile.owner) {
                return false;
            }
            if (projectile.friendlyFire || projectile.team == components::Team::Neutral) {
                return true;
            }
            // the projectile's team outlives its shooter, so a dead enemy's shots
            // still can't hit other enemies
            return projectile.team != components::teamOf(ecs, targetEntity);
        }

        void applyProjectileDamage(
            World& world,
            const ecs::Entity projectileEntity,
            const ecs::Entity targetEntity) {
            auto& ecs = world.getECS();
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
            // a critical hit, rolled per target, multiplies the damage (L6)
            const auto& damage = ecs.getComponent<components::DamageAmount>(projectileEntity);
            const bool critical = damage.critChance > 0.f && utility::random().chance(damage.critChance);
            const float amount = critical ? damage.amount * components::CritMultiplier : damage.amount;
            // only a hit that actually landed (not during invulnerability) claims the kill
            if (health.applyDamage(amount)) {
                health.lastAttacker = projectile.owner;
                flashEntity(world, targetEntity);
                if (ecs.hasComponent<components::Player>(targetEntity)) playSound(world, "player_hit", 0.8f);
                else playSound(world, "hit", 0.5f);
                // sparks where the shot landed (effects add entities, so take the
                // position before that)
                if (const auto* transform = ecs.tryGetComponent<components::Transform>(projectileEntity)) {
                    const auto position = transform->getPosition();
                    spawnEffect(world, "Impact", position, critical ? 1.8f : 1.f);
                }
            }
        }

        // A spell with a radius explodes where it hits: everything with health within the
        // radius that the shot may hit takes its damage too, once per projectile (L6).
        void explodeProjectile(World& world, const ecs::Entity projectileEntity) {
            auto& ecs = world.getECS();
            const auto* damage = ecs.tryGetComponent<components::DamageAmount>(projectileEntity);
            const auto* transform = ecs.tryGetComponent<components::Transform>(projectileEntity);
            if (!damage || damage->radius <= 0.f || !transform) return;
            const float radius = damage->radius;
            const auto centre = transform->getPosition();
            // copy the candidates first: damage, effects and sounds may add entities
            const auto nearby = world.getQuadtree().query(radius, centre);
            for (const auto entity : nearby) {
                if (entity == projectileEntity || !ecs.isEntityAlive(entity) ||
                    !ecs.hasComponent<components::Health>(entity) ||
                    !ecs.isEntityAlive(projectileEntity) ||
                    !canProjectileHit(ecs, ecs.getComponent<components::Projectile>(projectileEntity), entity)) {
                    continue;
                }
                applyProjectileDamage(world, projectileEntity, entity);
            }
            spawnEffect(world, "Explosion", centre, std::max(1.f, radius / 16.f));
            playSound(world, "explosion", 0.6f);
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

            applyProjectileDamage(world, projectileEntity, targetEntity);
            explodeProjectile(world, projectileEntity);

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

    void HitResponseSystem::applyContactDamage(World& world, const ecs::Entity player,
                                               const ecs::Entity enemy, const float damage) {
        auto& ecs = world.getECS();
        auto* health = ecs.tryGetComponent<components::Health>(player);
        if (!health || damage <= 0.f) return;
        if (!health->applyDamage(damage)) return; // invulnerable or already dead
        health->lastAttacker = enemy;
        flashEntity(world, player);
        playSound(world, "player_hit", 0.8f);
        // shove the ship away from the enemy so it can escape
        auto* body = ecs.tryGetComponent<components::Rigidbody>(player);
        const auto* playerTransform = ecs.tryGetComponent<components::Transform>(player);
        const auto* enemyTransform = ecs.tryGetComponent<components::Transform>(enemy);
        if (body && playerTransform && enemyTransform) {
            const auto away = playerTransform->getPosition() - enemyTransform->getPosition();
            if (away.lengthSquared() > 0.f) body->velocity += away.normalized() * ContactKnockback;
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
        // Enemy touching the player: damage every step of the contact; the player's
        // invulnerability time keeps it from draining health 60 times a second.
        const bool firstIsPlayer = ecs.hasComponent<components::Player>(first);
        const bool secondIsPlayer = ecs.hasComponent<components::Player>(second);
        if (firstIsPlayer != secondIsPlayer) {
            const auto player = firstIsPlayer ? first : second;
            const auto other = firstIsPlayer ? second : first;
            if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(other)) {
                applyContactDamage(getWorld(), player, other, enemy->contactDamage);
                return;
            }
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
