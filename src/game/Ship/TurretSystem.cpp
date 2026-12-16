#include "game/Ship/TurretSystem.h"

#include <algorithm>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Mouse.hpp>

#include "engine/Graphics/Drawable.h"
#include "game/Pilots/PilotStats.h"
#include "game/Ship/Controls.h"
#include "game/Ship/Player.h"
#include "engine/ECS/Transform.h"
#include "game/Ship/TurretMountLayout.h"
#include "engine/ECS/World.h"
#include "game/Inventory/Inventory.h"
#include "game/Drawing/Actions.h"
#include "game/Combat/Queries.h"
#include "game/Combat/Targeting.h"
#include "ui/Console.h"
#include "ui/PointerCapture.h"
#include "engine/Core/Math.h"

namespace ms::ship {
    void TurretSystem::update(const float elapsedTime) {
        synchronizeTurretEntities();
        shots.clear();
        const bool firing = isFiring();
        auto& world = getWorld();
        auto& ecs = world.getECS();
        auto& window = world.getMainWindow();
        const auto mouseTarget = window.mapPixelToCoords(sf::Mouse::getPosition(window));

        // the ships first: aiming may run Lua, which must not run inside the view
        ships.clear();
        ecs.view<Player, engine::ecs::Transform, engine::graphics::Drawable, TurretMountLayout>().each(
            [&](const engine::ecs::Entity player, const Player&, const engine::ecs::Transform&,
                const engine::graphics::Drawable& drawable, const TurretMountLayout&) {
                // a destroyed ship's turrets stop aiming and firing
                if (drawable.sprite && !combat::isDead(ecs, player)) ships.push_back(player);
            });
        for (const auto player : ships) {
            const auto* layout = ecs.tryGetComponent<TurretMountLayout>(player);
            const auto mounts = layout ? std::min(layout->topLeftOffsets.size(), inventory.turretMountCount()) : 0;
            // its pilot's fire rate and mana recharge, read once: aiming may run Lua
            const auto* pilot = ecs.tryGetComponent<pilots::PilotStats>(player);
            const Rates rates{.cooldown = pilot ? std::max(0.f, pilot->fireRate) : 1.f,
                              .mana = pilot ? std::max(0.f, pilot->manaRecharge) : 1.f};
            for (std::size_t index = 0; index < mounts; ++index) {
                if (auto shot = updateTurret(player, index, mouseTarget, elapsedTime, firing, rates)) shots.push_back(*shot);
            }
        }

        // fired after the view, because shooting creates projectile entities
        for (const auto& [mountIndex, owner, origin, aimAngleRadians] : shots) {
            if (auto* turret = inventory.turretAt(mountIndex)) turret->shoot(world, owner, origin, aimAngleRadians);
        }
    }

    void TurretSystem::reset() {
        turretEntities.clear();
        suppressFiringUntilRelease = false;
        spritesForVersion.reset();
        shots.clear();
    }

    bool TurretSystem::isFiring() {
        auto& world = getWorld();
        // the "fire" control: the left mouse button unless the player changed it (Controls.h)
        const auto fire = controlsOf(world).input("fire").value_or(sf::Mouse::Button::Left);
        const bool down = engine::input::isDown(fire) && !ui::Console::isOpen();
        // a key held while the window is in the background doesn't fire
        if (!engine::input::isMouse(fire)) {
            (void)pointerCapture.consumeInteraction(); // clicks on the UI don't matter to a key
            return down && world.getMainWindow().hasFocus();
        }
        const auto mouse = sf::Vector2f(sf::Mouse::getPosition(world.getMainWindow()));
        // a click that started on the UI doesn't fire until the button is let go
        if (down && pointerCapture.capturesPointer(mouse)) suppressFiringUntilRelease = true;
        suppressFiringUntilRelease |= pointerCapture.consumeInteraction();
        if (!down) suppressFiringUntilRelease = false;
        return down && !suppressFiringUntilRelease;
    }

    void TurretSystem::synchronizeTurretEntities() {
        auto& ecs = getWorld().getECS();
        const auto destroy = [&ecs](std::optional<engine::ecs::Entity>& entity) {
            if (entity) ecs.destroyEntity(*entity);
            entity.reset();
        };
        // once the player ship is destroyed its turrets go with it
        const bool playerExists = ecs.first<Player>() != engine::ecs::NullEntity;
        const auto mountCount = playerExists ? inventory.turretMountCount() : 0;
        while (turretEntities.size() > mountCount) {
            destroy(turretEntities.back());
            turretEntities.pop_back();
        }
        turretEntities.resize(mountCount);
        // icons are copied again only after the inventory changed
        const bool inventoryChanged = spritesForVersion != inventory.getVersion();
        spritesForVersion = inventory.getVersion();

        for (std::size_t index = 0; index < mountCount; ++index) {
            const auto* turret = inventory.turretAt(index);
            auto& entity = turretEntities[index];
            if (!turret) {
                destroy(entity);
                continue;
            }
            const bool created = !entity || !ecs.isEntityAlive(*entity);
            if (created) {
                entity = ecs.createEntity();
                ecs.addComponent<engine::ecs::Transform>(*entity);
            }
            if (created || inventoryChanged) updateTurretSprite(*entity, turret->getIcon());
        }
    }

    void TurretSystem::updateTurretSprite(const engine::ecs::Entity entity, const sf::Sprite* icon) {
        auto& ecs = getWorld().getECS();
        if (!icon) {
            ecs.removeComponent<engine::graphics::Drawable>(entity);
            return;
        }
        if (auto* drawable = ecs.tryGetComponent<engine::graphics::Drawable>(entity); drawable && drawable->sprite) {
            drawable->sprite->sprite = *icon;
            return;
        }
        engine::graphics::Drawable drawable;
        drawable.sprite = engine::graphics::AnimatedSprite::fromSprite(*icon);
        ecs.addComponent<engine::graphics::Drawable>(entity, std::move(drawable));
    }

    std::optional<TurretSystem::ShotRequest> TurretSystem::updateTurret(
        const engine::ecs::Entity player, const std::size_t mountIndex, const sf::Vector2f mouseTarget,
        const float elapsedTime, const bool firing, const Rates rates) {
        auto& ecs = getWorld().getECS();
        auto* turret = inventory.turretAt(mountIndex);
        if (!turret || mountIndex >= turretEntities.size() || !turretEntities[mountIndex]) return std::nullopt;
        if (turret->updateCooldown(elapsedTime * rates.cooldown, elapsedTime * rates.mana)) {
            // on the turret itself, with its own effects first
            ms::drawing::triggerAction(getWorld(), "recharge", *turretEntities[mountIndex], std::nullopt,
                                       {.effects = turret->getEffects()});
            turret = inventory.turretAt(mountIndex); // a Lua listener may have changed things
            if (!turret) return std::nullopt;
        }

        // where the hardpoint is now, from the ship's sprite and its layout
        const auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(player);
        const auto* drawable = ecs.tryGetComponent<engine::graphics::Drawable>(player);
        const auto* layout = ecs.tryGetComponent<TurretMountLayout>(player);
        if (!transform || !drawable || !drawable->sprite || !layout || mountIndex >= layout->topLeftOffsets.size()) {
            return std::nullopt;
        }
        const auto mountPosition = transform->getTransform().transformPoint(
            layout->topLeftOffsets[mountIndex] - drawable->sprite->sprite.getOrigin());

        // may run Lua: the pointers above are not used past this line
        const auto target = aimPoint(*turret, player, mountPosition, mouseTarget);

        auto* turretTransform = ecs.tryGetComponent<engine::ecs::Transform>(*turretEntities[mountIndex]);
        if (!turretTransform) return std::nullopt;
        turretTransform->setPosition(mountPosition);
        if (!target) return std::nullopt;
        const auto displacement = *target - mountPosition;
        if (displacement == sf::Vector2f{}) return std::nullopt;

        turretTransform->setRotation(engine::core::rotationFromDirection(displacement));
        // looked up again: the target function may have changed the inventory
        turret = inventory.turretAt(mountIndex);
        if (!firing || !turret || !turret->readyToShoot()) return std::nullopt;
        return ShotRequest{.mountIndex = mountIndex,
                           .owner = player,
                           .origin = mountPosition,
                           .aimAngleRadians = engine::core::angleFromDirection(displacement).asRadians()};
    }

    std::optional<sf::Vector2f> TurretSystem::aimPoint(const inventory::Turret& turret, const engine::ecs::Entity player,
                                                       const sf::Vector2f mountPosition,
                                                       const sf::Vector2f mouseTarget) const {
        if (turret.getTargetMode() == inventory::TurretTargetMode::Manual) return mouseTarget;
        auto& world = getWorld();
        if (const auto picked = turret.pickTarget(world, player, mountPosition)) {
            // an entity that is gone (or has no position) is no target
            if (picked->entity != engine::ecs::NullEntity) return combat::positionOf(world.getECS(), picked->entity);
            return picked->point;
        }
        // no target function (or it failed): auto turrets aim at the nearest enemy on screen
        return combat::positionOf(world.getECS(), combat::nearestEnemy(world, mountPosition));
    }
}
