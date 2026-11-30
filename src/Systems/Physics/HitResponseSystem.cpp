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
#include "Systems/Drawing/Actions.h"
#include "Systems/Drawing/Effects.h"
#include "Systems/Projectiles/ProjectileSpawner.h"
#include "Systems/Queries.h"
#include "Utility/Random.h"

namespace ms::systems {
    namespace {
        bool canProjectileHit(ecs::ECS& ecs, const components::Projectile& projectile, const ecs::Entity target) {
            if (ecs.isEntityAlive(projectile.owner) && target == projectile.owner) return false;
            if (projectile.friendlyFire || projectile.team == components::Team::Neutral) return true;
            // the projectile's team outlives its shooter, so a dead enemy's shots
            // still can't hit other enemies
            return projectile.team != teamOf(ecs, target);
        }

        // damage, flash, sound and sparks for one target of one projectile
        void applyProjectileDamage(World& world, const ecs::Entity projectileEntity, const ecs::Entity target) {
            auto& ecs = world.getECS();
            const auto* damage = ecs.tryGetComponent<components::DamageAmount>(projectileEntity);
            auto* health = ecs.tryGetComponent<components::Health>(target);
            if (!damage || !health) return;
            auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);
            // hits are reported every step while overlapping; piercing projectiles
            // would otherwise deal damage every frame they pass through a target
            if (!projectile.damagedEntities.insert(target).second || health->dead) return;

            // a critical hit, rolled per target, multiplies the damage (L6)
            const bool critical = damage->critChance > 0.f && utility::random().chance(damage->critChance);
            // only a hit that actually landed (not during invulnerability) claims the kill
            if (!health->applyDamage(critical ? damage->amount * components::CritMultiplier : damage->amount)) return;
            health->lastAttacker = projectile.owner;
            flashEntity(world, target);
            if (ecs.hasComponent<components::Player>(target)) playSound(world, "player_hit", 0.8f);
            else playSound(world, "hit", 0.5f);
            // sparks where the shot landed (effects add entities, so take the position first)
            const auto position = positionOf(ecs, projectileEntity);
            if (position) spawnEffect(world, "Impact", *position, critical ? 1.8f : 1.f);
            triggerAction(world, "hit", target, position);
            if (critical) triggerAction(world, "crit", target, position);
            triggerAction(world, "impact", projectileEntity, position);
        }

        // A spell with a radius explodes where it hits: everything with health within the
        // radius that the shot may hit takes its damage too, once per projectile (L6).
        void explodeProjectile(World& world, const ecs::Entity projectileEntity) {
            auto& ecs = world.getECS();
            const auto* damage = ecs.tryGetComponent<components::DamageAmount>(projectileEntity);
            const auto centre = positionOf(ecs, projectileEntity);
            if (!damage || damage->radius <= 0.f || !centre) return;
            const float radius = damage->radius;
            // copy the candidates first: damage, effects and sounds may add entities
            for (const auto entity : world.getQuadtree().query(radius, *centre)) {
                if (entity == projectileEntity || !ecs.hasComponent<components::Health>(entity)) continue;
                const auto* projectile = ecs.tryGetComponent<components::Projectile>(projectileEntity);
                if (!projectile || !canProjectileHit(ecs, *projectile, entity)) continue;
                applyProjectileDamage(world, projectileEntity, entity);
            }
            spawnEffect(world, "Explosion", *centre, std::max(1.f, radius / 16.f));
            playSound(world, "explosion", 0.6f);
            triggerAction(world, "explode", projectileEntity, *centre);
        }

        void handleProjectileHit(World& world, const ecs::Entity projectileEntity, const ecs::Entity target,
                                 const sf::Vector2f hitNormal) {
            auto& ecs = world.getECS();
            auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);
            if (projectile.penetrating && !projectile.piercing && !projectile.hitEntities.insert(target).second) return;

            applyProjectileDamage(world, projectileEntity, target);
            explodeProjectile(world, projectileEntity);

            // copies: the hooks may add entities and move the component
            const auto hooks = projectile.modifierHooks;
            const bool survivesHit = projectile.piercing || projectile.penetrating;
            const auto triggerType = projectile.triggerType;
            inventory::ModifierContext context{
                .world = world, .projectileEntity = projectileEntity, .targetEntity = target, .hitNormal = hitNormal};
            if (triggerType == inventory::TriggerType::Collision || triggerType == inventory::TriggerType::Timer) {
                releaseProjectilePayload(world, projectileEntity);
            }

            inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onCollision, context);
            if (survivesHit || !ecs.hasComponent<components::Projectile>(projectileEntity)) return;

            inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onDeath, context);
            ecs.destroyEntity(projectileEntity);
        }
    }

    void HitResponseSystem::applyContactDamage(World& world, const ecs::Entity player, const ecs::Entity enemy,
                                               const float damage) {
        auto& ecs = world.getECS();
        auto* health = ecs.tryGetComponent<components::Health>(player);
        if (!health || damage <= 0.f || !health->applyDamage(damage)) return; // invulnerable or already dead
        health->lastAttacker = enemy;
        flashEntity(world, player);
        playSound(world, "player_hit", 0.8f);
        // shove the ship away from the enemy so it can escape
        auto* body = ecs.tryGetComponent<components::Rigidbody>(player);
        const auto playerPosition = positionOf(ecs, player);
        const auto enemyPosition = positionOf(ecs, enemy);
        if (body && playerPosition && enemyPosition) {
            const auto away = *playerPosition - *enemyPosition;
            if (away.lengthSquared() > 0.f) body->velocity += away.normalized() * ContactKnockback;
        }
        triggerAction(world, "hit", player, playerPosition);
    }

    HitResponseSystem::HitResponseSystem(EventBus& events)
        : hitDetectedConnection(events.subscribe<Event::HitDetected>(
              [this](const Event::HitDetected& event) { handleHitDetected(event); })) {}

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
        auto& world = getWorld();
        auto& ecs = world.getECS();
        if (!ecs.isEntityAlive(event.first) || !ecs.isEntityAlive(event.second)) return;

        // Enemy touching the player: damage every step of the contact; the player's
        // invulnerability time keeps it from draining health 60 times a second.
        if (const auto pair = oneWith<components::Player>(ecs, event.first, event.second)) {
            const auto [player, other] = *pair;
            if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(other)) {
                applyContactDamage(world, player, other, enemy->contactDamage);
                return;
            }
        }
        // Overlaps are reported every step. Only the first step of a contact counts,
        // so knockback and on_collision hooks fire once per contact at any frame rate.
        const auto key = ecs::pairKey(event.first, event.second);
        currentContacts.insert(key);
        if (previousContacts.contains(key)) return;

        const auto pair = oneWith<components::Projectile>(ecs, event.first, event.second);
        if (!pair) return;
        const auto [projectile, target] = *pair;
        if (!canProjectileHit(ecs, ecs.getComponent<components::Projectile>(projectile), target)) return;
        handleProjectileHit(world, projectile, target, {});
    }
}
