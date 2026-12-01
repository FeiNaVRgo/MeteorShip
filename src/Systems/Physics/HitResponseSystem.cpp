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
#include "Systems/Health/Damage.h"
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

        // the projectile's hooks, copied: a hook may add entities and move the component
        inventory::SharedList<inventory::ProjectileModifierHook> hooksOf(ecs::ECS& ecs, const ecs::Entity projectile) {
            const auto* component = ecs.tryGetComponent<components::Projectile>(projectile);
            return component ? component->modifierHooks : inventory::SharedList<inventory::ProjectileModifierHook>{};
        }

        // The team rules (canProjectileHit), then the spell's can_hit hooks, which may
        // say otherwise (B2): a shot that heals allies, one that passes through shields...
        bool mayHit(World& world, const ecs::Entity projectileEntity, const ecs::Entity target) {
            auto& ecs = world.getECS();
            const auto* projectile = ecs.tryGetComponent<components::Projectile>(projectileEntity);
            if (!projectile) return false;
            inventory::ModifierContext context{.world = world, .projectileEntity = projectileEntity,
                                               .targetEntity = target,
                                               .allowed = canProjectileHit(ecs, *projectile, target)};
            inventory::invokeHooks(hooksOf(ecs, projectileEntity), &inventory::ProjectileModifierHook::canHit,
                                   context);
            return context.allowed && ecs.isEntityAlive(projectileEntity) && ecs.isEntityAlive(target);
        }

        // damage (through dealDamage, which also does the flash, sound and "hit"), then
        // sparks and "impact" for one target of one projectile
        void applyProjectileDamage(World& world, const ecs::Entity projectileEntity, const ecs::Entity target) {
            auto& ecs = world.getECS();
            const auto* damage = ecs.tryGetComponent<components::DamageAmount>(projectileEntity);
            const auto* health = ecs.tryGetComponent<components::Health>(target);
            if (!damage || !health) return;
            auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);
            // hits are reported every step while overlapping; piercing projectiles
            // would otherwise deal damage every frame they pass through a target
            if (!projectile.damagedEntities.insert(target).second || health->dead) return;

            // a critical hit, rolled per target, multiplies the damage (L6)
            const bool critical = damage->critChance > 0.f && utility::random().chance(damage->critChance);
            // the spell's on_damage hooks may change the amount (B3); copied first, since
            // hooks and dealDamage's effects add entities, which may move components
            inventory::ModifierContext context{
                .world = world, .projectileEntity = projectileEntity, .targetEntity = target,
                .amount = critical ? damage->amount * components::CritMultiplier : damage->amount,
                .damageType = damage->type, .critical = critical};
            const auto position = positionOf(ecs, projectileEntity);
            inventory::invokeHooks(hooksOf(ecs, projectileEntity), &inventory::ProjectileModifierHook::onDamage,
                                   context);
            if (!ecs.isEntityAlive(projectileEntity)) return;
            const DamageInfo hit{
                .amount = context.amount,
                .source = projectileEntity, // credits whoever fired it
                .type = context.damageType,
                .position = position,
                .critical = critical,
            };
            if (!dealDamage(world, target, hit)) return;
            // the sparks where the shot landed are "impact" (and "crit") effects in actions.json
            triggerAction(world, "impact", projectileEntity, hit.position,
                          {.source = responsibleFor(ecs, projectileEntity), .target = target});
        }

        // A spell with a radius explodes where it hits: everything with health within the
        // radius that the shot may hit takes its damage too, once per projectile (L6).
        void explodeProjectile(World& world, const ecs::Entity projectileEntity) {
            auto& ecs = world.getECS();
            const auto* damage = ecs.tryGetComponent<components::DamageAmount>(projectileEntity);
            const auto centre = positionOf(ecs, projectileEntity);
            if (!damage || damage->radius <= 0.f || !centre) return;
            const float radius = damage->radius;
            // the spell's on_explode hooks may take the blast damage over (B4)
            inventory::ModifierContext context{
                .world = world, .projectileEntity = projectileEntity, .damageType = damage->type, .radius = radius};
            inventory::invokeHooks(hooksOf(ecs, projectileEntity), &inventory::ProjectileModifierHook::onExplode,
                                   context);
            // copy the candidates first: damage, effects and sounds may add entities
            if (context.explodes && ecs.isEntityAlive(projectileEntity)) {
                for (const auto entity : world.getQuadtree().query(radius, *centre)) {
                    if (entity == projectileEntity || !ecs.hasComponent<components::Health>(entity)) continue;
                    if (!mayHit(world, projectileEntity, entity)) continue;
                    applyProjectileDamage(world, projectileEntity, entity);
                }
            }
            if (!ecs.isEntityAlive(projectileEntity)) return;
            // its effects (actions.json: sprite, light, sound) go off; the sprites grow with the blast
            triggerAction(world, "explode", projectileEntity, *centre,
                          {.scale = std::max(1.f, radius / 16.f), .source = responsibleFor(ecs, projectileEntity),
                           .radius = radius});
        }

        // from the target's centre towards the projectile, length 1; zero when unknown
        sf::Vector2f hitNormalOf(ecs::ECS& ecs, const ecs::Entity projectile, const ecs::Entity target) {
            const auto from = positionOf(ecs, target);
            const auto to = positionOf(ecs, projectile);
            if (!from || !to || *from == *to) return {};
            return (*to - *from).normalized();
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
            const auto triggerType = projectile.triggerType;
            inventory::ModifierContext context{
                .world = world, .projectileEntity = projectileEntity, .targetEntity = target, .hitNormal = hitNormal,
                // the stats' answer; on_collision hooks may overrule it (B1)
                .survives = projectile.piercing || projectile.penetrating};
            if (triggerType == inventory::TriggerType::Collision || triggerType == inventory::TriggerType::Timer) {
                releaseProjectilePayload(world, projectileEntity);
            }

            inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onCollision, context);
            if (context.survives || !ecs.hasComponent<components::Projectile>(projectileEntity)) return;

            inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onDeath, context);
            ecs.destroyEntity(projectileEntity);
        }
    }

    void HitResponseSystem::applyContactDamage(World& world, const ecs::Entity player, const ecs::Entity enemy,
                                               const float damage) {
        auto& ecs = world.getECS();
        const auto playerPosition = positionOf(ecs, player);
        const auto enemyPosition = positionOf(ecs, enemy);
        // nothing more happens while the ship is invulnerable or already dead
        if (!dealDamage(world, player, {.amount = damage, .source = enemy, .type = components::DamageType::Melee,
                                        .position = playerPosition})) {
            return;
        }
        // shove the ship away from the enemy so it can escape (looked up after
        // dealDamage, whose effects may have moved the component)
        auto* body = ecs.tryGetComponent<components::Rigidbody>(player);
        if (body && playerPosition && enemyPosition) {
            const auto away = *playerPosition - *enemyPosition;
            if (away.lengthSquared() > 0.f) body->velocity += away.normalized() * ContactKnockback;
        }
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

        // Overlaps are reported every step. Only the first step of a contact counts for
        // hooks and knockback, so they fire once per contact at any frame rate.
        const auto key = ecs::pairKey(event.first, event.second);
        currentContacts.insert(key);
        const bool newContact = !previousContacts.contains(key);

        // Enemy touching the player: its on_contact once, then damage every step of the
        // contact; the player's invulnerability time keeps it from draining health 60
        // times a second.
        if (const auto pair = oneWith<components::Player>(ecs, event.first, event.second)) {
            const auto [player, other] = *pair;
            if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(other)) {
                if (newContact && !isDead(ecs, other)) {
                    components::runEnemyHook(*enemy, &components::EnemyHooks::onContact,
                                             {.world = world, .entity = other, .ship = player});
                }
                // looked up again: the hook may have changed or removed it
                if (const auto* still = ecs.tryGetComponent<components::Enemy>(other)) {
                    applyContactDamage(world, player, other, still->contactDamage);
                }
                return;
            }
        }
        if (!newContact) return;

        const auto pair = oneWith<components::Projectile>(ecs, event.first, event.second);
        if (!pair) return;
        const auto [projectile, target] = *pair;
        if (!mayHit(world, projectile, target)) return;
        handleProjectileHit(world, projectile, target, hitNormalOf(ecs, projectile, target));
    }
}
