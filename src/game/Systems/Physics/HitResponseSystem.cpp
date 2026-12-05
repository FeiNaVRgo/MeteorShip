#include "game/Systems/Physics/HitResponseSystem.h"

#include <algorithm>

#include "game/Components/Damage.h"
#include "game/Components/Enemy.h"
#include "game/Components/Health.h"
#include "game/Components/Player.h"
#include "game/Components/Projectile.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Health/Damage.h"
#include "game/Systems/Projectiles/ProjectileSpawner.h"
#include "game/Systems/Queries.h"
#include "engine/Utility/Random.h"

namespace ms::systems {
    namespace {
        bool canProjectileHit(engine::ecs::ECS& ecs, const components::Projectile& projectile, const engine::ecs::Entity target) {
            // a piercing shot that has flown 5 steps hurts anyone, its shooter too (Noita)
            const bool piercingFire = projectile.piercingFriendlyFire();
            if (ecs.isEntityAlive(projectile.owner) && target == projectile.owner) return piercingFire;
            if (projectile.friendlyFire || piercingFire || projectile.team == engine::components::Team::Neutral) return true;
            // the projectile's team outlives its shooter, so a dead enemy's shots
            // still can't hit other enemies
            return projectile.team != teamOf(ecs, target);
        }

        // the projectile's hooks, copied: a hook may add entities and move the component
        inventory::SharedList<inventory::ProjectileModifierHook> hooksOf(engine::ecs::ECS& ecs, const engine::ecs::Entity projectile) {
            const auto* component = ecs.tryGetComponent<components::Projectile>(projectile);
            return component ? component->modifierHooks : inventory::SharedList<inventory::ProjectileModifierHook>{};
        }

        // The team rules (canProjectileHit), then the spell's can_hit hooks, which may
        // say otherwise (B2): a shot that heals allies, one that passes through shields...
        bool mayHit(engine::World& world, const engine::ecs::Entity projectileEntity, const engine::ecs::Entity target) {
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
        void applyProjectileDamage(engine::World& world, const engine::ecs::Entity projectileEntity, const engine::ecs::Entity target) {
            auto& ecs = world.getECS();
            const auto* damage = ecs.tryGetComponent<components::DamageAmount>(projectileEntity);
            const auto* health = ecs.tryGetComponent<components::Health>(target);
            if (!damage || !health) return;
            auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);
            // hits are reported every step while overlapping: a target takes the damage
            // once, or from a piercing shot every step it is inside (claimDamage)
            if (!projectile.claimDamage(target) || health->dead) return;

            // a critical hit, rolled per target, multiplies the damage (L6)
            const bool critical = damage->critChance > 0.f && engine::utility::random().chance(damage->critChance);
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
        void explodeProjectile(engine::World& world, const engine::ecs::Entity projectileEntity) {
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
                for (const auto entity : world.getSpatialIndex().query(radius, *centre)) {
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

        // A collision trigger releases its payload when it hits something, and so does a
        // timer that hits something before it runs out (Noita: it acts like a trigger).
        bool releasesOnHit(const inventory::TriggerType trigger) {
            return trigger == inventory::TriggerType::Collision || trigger == inventory::TriggerType::Timer;
        }

        // from the target's centre towards the projectile, length 1; zero when unknown
        sf::Vector2f hitNormalOf(engine::ecs::ECS& ecs, const engine::ecs::Entity projectile, const engine::ecs::Entity target) {
            const auto from = positionOf(ecs, target);
            const auto to = positionOf(ecs, projectile);
            if (!from || !to || *from == *to) return {};
            return (*to - *from).normalized();
        }

        void handleProjectileHit(engine::World& world, const engine::ecs::Entity projectileEntity, const engine::ecs::Entity target,
                                 const sf::Vector2f hitNormal) {
            auto& ecs = world.getECS();
            if (auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);
                projectile.penetrating && !projectile.piercing && !projectile.hitEntities.insert(target).second) {
                return;
            }

            applyProjectileDamage(world, projectileEntity, target);
            explodeProjectile(world, projectileEntity);

            // looked up again: the hooks above may have added entities, which moves the
            // component (ECS audit, ECS3), or changed it. Then copied, for the hooks below.
            const auto* projectile = ecs.tryGetComponent<components::Projectile>(projectileEntity);
            if (!projectile) return;
            const auto hooks = projectile->modifierHooks;
            const auto triggerType = projectile->triggerType;
            inventory::ModifierContext context{
                .world = world, .projectileEntity = projectileEntity, .targetEntity = target, .hitNormal = hitNormal,
                // the stats' answer; on_collision hooks may overrule it (B1)
                .survives = projectile->piercing || projectile->penetrating};
            if (releasesOnHit(triggerType)) releaseProjectilePayload(world, projectileEntity);

            inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onCollision, context);
            if (context.survives || !ecs.hasComponent<components::Projectile>(projectileEntity)) return;

            // it ends here, and an expiration trigger goes off whenever its projectile ends
            // (Noita's Expiration Trigger), not only when its life runs out
            if (triggerType == inventory::TriggerType::Expiration) releaseProjectilePayload(world, projectileEntity);
            inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onDeath, context);
            if (ecs.isEntityAlive(projectileEntity)) ecs.destroyEntity(projectileEntity);
        }

        // A piercing shot still inside a target it hit (Noita's Piercing Shot): every step
        // it hurts it again (as often as damage_every allows), and a collision or timer
        // trigger releases its payload again. The rest of a hit (the blast, on_collision)
        // happens on the first step only.
        void handlePiercingContact(engine::World& world, const engine::ecs::Entity projectileEntity, const engine::ecs::Entity target) {
            applyProjectileDamage(world, projectileEntity, target);
            const auto* projectile = world.getECS().tryGetComponent<components::Projectile>(projectileEntity);
            if (projectile && releasesOnHit(projectile->triggerType)) releaseProjectilePayload(world, projectileEntity);
        }
    }

    void HitResponseSystem::applyContactDamage(engine::World& world, const engine::ecs::Entity player, const engine::ecs::Entity enemy,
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
        auto* body = ecs.tryGetComponent<engine::components::Rigidbody>(player);
        if (body && playerPosition && enemyPosition) {
            const auto away = *playerPosition - *enemyPosition;
            if (away.lengthSquared() > 0.f) body->velocity += away.normalized() * ContactKnockback;
        }
    }

    HitResponseSystem::HitResponseSystem(engine::EventBus& events)
        : hitDetectedConnection(events.subscribe<engine::Event::HitDetected>(
              [this](const engine::Event::HitDetected& event) { handleHitDetected(event); })) {}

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

    void HitResponseSystem::handleHitDetected(const engine::Event::HitDetected& event) {
        auto& world = getWorld();
        auto& ecs = world.getECS();
        if (!ecs.isEntityAlive(event.first) || !ecs.isEntityAlive(event.second)) return;

        // Overlaps are reported every step. Only the first step of a contact counts for
        // hooks and knockback, so they fire once per contact at any frame rate.
        const auto key = engine::ecs::pairKey(event.first, event.second);
        const bool newContact = !previousContacts.contains(key);

        // Enemy touching the player: its on_contact once, then damage every step of the
        // contact; the player's invulnerability time keeps it from draining health 60
        // times a second.
        if (const auto pair = oneWith<components::Player>(ecs, event.first, event.second)) {
            const auto [player, other] = *pair;
            if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(other)) {
                currentContacts.insert(key);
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
        const auto pair = oneWith<components::Projectile>(ecs, event.first, event.second);
        if (!pair) return;
        const auto [projectile, target] = *pair;
        const auto& component = ecs.getComponent<components::Projectile>(projectile);
        // one whose life ran out this step has already ended
        if (component.pendingRemoval) return;
        const bool piercing = component.piercing;

        if (!newContact) {
            // the same contact goes on; only a piercing shot does more than its first step
            currentContacts.insert(key);
            if (piercing && mayHit(world, projectile, target)) handlePiercingContact(world, projectile, target);
            return;
        }
        // A contact starts on the first step the shot may hit the target, so one that
        // becomes able to while inside it (a piercing shot leaving its shooter) still hits.
        if (!mayHit(world, projectile, target)) return;
        currentContacts.insert(key);
        handleProjectileHit(world, projectile, target, hitNormalOf(ecs, projectile, target));
    }
}
