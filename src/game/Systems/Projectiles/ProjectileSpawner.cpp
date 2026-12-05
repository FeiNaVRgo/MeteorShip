#include "ProjectileSpawner.h"

#include <algorithm>
#include <cmath>
#include <variant>

#include "Components/ActionEffects.h"
#include "Components/Damage.h"
#include "Components/Light.h"
#include "Components/BoundingBox.h"
#include "Components/Drawable.h"
#include "Components/Hitbox.h"
#include "Components/Projectile.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Systems/Drawing/Actions.h"
#include "Systems/Queries.h"
#include "Utility/Math.h"

namespace ms::systems {
    ecs::Entity spawnProjectile(
        World& world,
        const ecs::Entity owner,
        const sf::Vector2f origin,
        const float angleRadians,
        const float speedMultiplier,
        const inventory::ShootableSpell& spellInfo) {
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<components::Transform>(entity);
        transform.setPosition(origin);
        const auto direction = utility::directionFromAngle(sf::radians(angleRadians));
        transform.setRotation(utility::rotationFromDirection(direction));

        // spells from JSON always have a speed; one made in Lua may not
        const float speed = spellInfo.finalStats.speed.value_or(inventory::DefaultProjectileSpeed) * speedMultiplier;

        auto& rigidbody = ecs.addComponent<components::Rigidbody>(entity);
        rigidbody.velocity = direction * speed;

        sf::Vector2f boundsSize(inventory::DefaultProjectileSize, inventory::DefaultProjectileSize);
        auto& projectile = ecs.addComponent<components::Projectile>(entity);
        projectile.owner = owner;
        projectile.team = teamOf(ecs, owner);
        projectile.speedMultiplier = speedMultiplier;
        projectile.lifeTime = spellInfo.finalStats.lifeTime;
        projectile.friendlyFire = spellInfo.finalStats.friendlyFire;
        projectile.piercing = spellInfo.finalStats.Piercing;
        projectile.penetrating = spellInfo.finalStats.Penetrating;
        projectile.damageEvery = spellInfo.finalStats.damageEvery.value_or(0.f);
        projectile.triggerType = spellInfo.finalStats.triggerType;
        projectile.payloadFormation = spellInfo.payloadFormation;
        projectile.timer = spellInfo.finalStats.timerLifeTime.value_or(0.f);
        projectile.payload = spellInfo.payload;
        projectile.modifierHooks = spellInfo.modifierHooks;

        // the spell's projectile animation, or else its icon
        components::Drawable drawable;
        if (const auto* animated = spellInfo.spell.getProjectileSprite()) {
            drawable.sprite = animated->createInstance();
        } else if (const auto* icon = spellInfo.spell.getIcon()) {
            drawable.sprite.emplace(icon->getTexture(), icon->getTextureRect(), 1, std::nullopt);
        }
        if (drawable.sprite) {
            drawable.glow = spellInfo.spell.getProjectileGlow();
            boundsSize = sf::Vector2f(drawable.sprite->rect.size);
            ecs.addComponent<components::Drawable>(entity, std::move(drawable));
        }

        // the spell's "hitbox" wins over its sprite's size
        if (const auto& size = spellInfo.spell.getProjectileSize()) boundsSize = *size;
        const auto halfSize = boundsSize / 2.f;
        ecs.addComponent<components::BoundingBox>(
            entity, components::BoundingBox{utility::centeredRect(origin, boundsSize)});
        ecs.addComponent<components::Hitbox>(
            entity,
            components::Hitbox{{sf::FloatRect(-halfSize, boundsSize)}});

        auto& damage = ecs.addComponent<components::DamageAmount>(entity);
        damage.type = spellInfo.finalStats.damageType.value_or(components::DamageType::Projectile);
        damage.amount = spellInfo.finalStats.damage.value_or(damage.amount);
        damage.critChance = std::clamp(spellInfo.finalStats.critChanceBonus.value_or(0.f) / 100.f, 0.f, 1.f);
        damage.radius = std::max(0.f, spellInfo.finalStats.radius.value_or(0.f));

        if (const auto& light = spellInfo.spell.getProjectileLight()) {
            ecs.addComponent<components::Light>(entity, *light);
        }
        if (const auto& effects = spellInfo.spell.getEffects()) {
            ecs.addComponent<components::ActionEffects>(entity, components::ActionEffects{effects});
        }

        inventory::ModifierContext context{.world = world, .projectileEntity = entity};
        const auto hooks = projectile.modifierHooks; // the hooks may add entities and move the component
        inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onInit, context);

        if (ecs.isEntityAlive(entity)) triggerAction(world, "launch", entity, origin);
        return entity;
    }

    ecs::Entity castSpell(
        World& world,
        const ecs::Entity owner,
        const sf::Vector2f origin,
        const float angleRadians,
        const float speedMultiplier,
        const inventory::ShootableSpell& spellInfo) {
        if (const auto* utility = std::get_if<inventory::Utility>(&spellInfo.spell.getProjectileType())) {
            if (utility->uti) {
                inventory::CastContext context{
                    .world = world, .owner = owner, .origin = origin, .aimAngle = angleRadians};
                utility->uti(context);
            }
            return ecs::NullEntity;
        }
        return spawnProjectile(world, owner, origin, angleRadians, speedMultiplier, spellInfo);
    }

    void releaseProjectilePayload(World& world, const ecs::Entity projectileEntity) {
        auto& ecs = world.getECS();
        if (!ecs.isEntityAlive(projectileEntity) ||
            !ecs.hasComponent<components::Projectile>(projectileEntity) ||
            !ecs.hasComponent<components::Transform>(projectileEntity) ||
            !ecs.hasComponent<components::Rigidbody>(projectileEntity)) {
            return;
        }

        auto& projectile = ecs.getComponent<components::Projectile>(projectileEntity);

        const auto owner = projectile.owner;
        // the shooter may be gone by now, so the fragments inherit the parent's team
        const auto team = projectile.team;
        const auto speedMultiplier = projectile.speedMultiplier;
        const auto payload = projectile.payload;
        const auto& transform = ecs.getComponent<components::Transform>(projectileEntity);
        const auto origin = transform.getPosition();
        const auto velocity = ecs.getComponent<components::Rigidbody>(projectileEntity).velocity;
        const auto direction = velocity.x == 0.f && velocity.y == 0.f
                                   ? utility::angleToVector(transform.getRotation())
                                   : velocity;
        // the spell's on_release hooks may turn the release (B6); copies first, since
        // hooks may add entities, which moves components
        const auto formation = projectile.payloadFormation;
        const auto hooks = projectile.modifierHooks;
        inventory::ModifierContext context{.world = world, .projectileEntity = projectileEntity,
                                           .releaseAngle = utility::angleFromDirection(direction).asRadians()};
        inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onRelease, context);
        const float angleRadians = context.releaseAngle;
        const auto payloadAngles = formation.calculateAngles(payload.size(), angleRadians);
        if (!payload.empty()) triggerAction(world, "release", projectileEntity, origin);

        for (std::size_t index = 0; index < payload.size(); ++index) {
            const float payloadAngle = index < payloadAngles.size()
                                           ? payloadAngles[index]
                                           : angleRadians;
            const auto child = castSpell(world, owner, origin, payloadAngle, speedMultiplier, payload[index]);
            // a utility spell makes no projectile, and an on_init hook may have removed it
            if (auto* projectile = ecs.tryGetComponent<components::Projectile>(child)) projectile->team = team;
        }
    }
}
