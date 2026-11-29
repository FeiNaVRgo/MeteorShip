#include "TurretSystem.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Mouse.hpp>

#include "Components/Drawable.h"
#include "Components/Enemy.h"
#include "Components/Player.h"
#include "Components/Transform.h"
#include "Components/TurretMountLayout.h"
#include "ECS/World.h"
#include "Inventory/Inventory.h"
#include "Systems/Queries.h"
#include "UI/Console.h"
#include "UI/PointerCapture.h"
#include "Utility/Math.h"

namespace ms::systems {
    void TurretSystem::update(const float elapsedTime) {
        synchronizeTurretEntities();
        shots.clear();
        const bool firing = isFiring();
        auto& world = getWorld();
        auto& ecs = world.getECS();
        auto& window = world.getMainWindow();
        const auto mouseTarget = window.mapPixelToCoords(sf::Mouse::getPosition(window));

        ecs.view<components::Player, components::Transform, components::Drawable, components::TurretMountLayout>().each(
            [&](const ecs::Entity player, const components::Player&, const components::Transform& transform,
                const components::Drawable& drawable, const components::TurretMountLayout& layout) {
                // a destroyed ship's turrets stop aiming and firing
                if (!drawable.sprite || isDead(ecs, player)) return;
                const auto origin = drawable.sprite->sprite.getOrigin();
                const auto mounts = std::min(layout.topLeftOffsets.size(), inventory.turretMountCount());
                for (std::size_t index = 0; index < mounts; ++index) {
                    if (auto shot = updateTurret(player, transform, origin, layout.topLeftOffsets[index], index,
                                                 mouseTarget, elapsedTime, firing)) {
                        shots.push_back(*shot);
                    }
                }
            });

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
        const bool mouseDown = sf::Mouse::isButtonPressed(sf::Mouse::Button::Left) && !ui::Console::isOpen();
        const auto mouse = sf::Vector2f(sf::Mouse::getPosition(getWorld().getMainWindow()));
        // a click that started on the UI doesn't fire until the button is let go
        if (mouseDown && pointerCapture.capturesPointer(mouse)) suppressFiringUntilRelease = true;
        suppressFiringUntilRelease |= pointerCapture.consumeInteraction();
        if (!mouseDown) suppressFiringUntilRelease = false;
        return mouseDown && !suppressFiringUntilRelease;
    }

    void TurretSystem::synchronizeTurretEntities() {
        auto& ecs = getWorld().getECS();
        const auto destroy = [&ecs](std::optional<ecs::Entity>& entity) {
            if (entity) ecs.destroyEntity(*entity);
            entity.reset();
        };
        // once the player ship is destroyed its turrets go with it
        const bool playerExists = ecs.first<components::Player>() != ecs::NullEntity;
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
                ecs.addComponent<components::Transform>(*entity);
            }
            if (created || inventoryChanged) updateTurretSprite(*entity, turret->getIcon());
        }
    }

    void TurretSystem::updateTurretSprite(const ecs::Entity entity, const sf::Sprite* icon) {
        auto& ecs = getWorld().getECS();
        if (!icon) {
            ecs.removeComponent<components::Drawable>(entity);
            return;
        }
        if (auto* drawable = ecs.tryGetComponent<components::Drawable>(entity); drawable && drawable->sprite) {
            drawable->sprite->sprite = *icon;
            return;
        }
        components::Drawable drawable;
        drawable.sprite = graphics::AnimatedSprite::fromSprite(*icon);
        ecs.addComponent<components::Drawable>(entity, std::move(drawable));
    }

    std::optional<TurretSystem::ShotRequest> TurretSystem::updateTurret(
        const ecs::Entity player, const components::Transform& playerTransform, const sf::Vector2f spriteOrigin,
        const sf::Vector2f mountOffset, const std::size_t mountIndex, const sf::Vector2f mouseTarget,
        const float elapsedTime, const bool firing) {
        auto& ecs = getWorld().getECS();
        auto* turret = inventory.turretAt(mountIndex);
        if (!turret || mountIndex >= turretEntities.size() || !turretEntities[mountIndex]) return std::nullopt;
        auto* turretTransform = ecs.tryGetComponent<components::Transform>(*turretEntities[mountIndex]);
        if (!turretTransform) return std::nullopt;

        turret->updateCooldown(elapsedTime);
        const auto mountPosition = playerTransform.getTransform().transformPoint(mountOffset - spriteOrigin);
        turretTransform->setPosition(mountPosition);

        const auto target = turret->getTargetMode() == inventory::TurretTargetMode::Manual
            ? std::optional{mouseTarget}
            : findNearestEnemy(player, mountPosition);
        if (!target) return std::nullopt;
        const auto displacement = *target - mountPosition;
        if (displacement == sf::Vector2f{}) return std::nullopt;

        turretTransform->setRotation(utility::rotationFromDirection(displacement));
        if (!firing || !turret->readyToShoot()) return std::nullopt;
        return ShotRequest{.mountIndex = mountIndex,
                           .owner = player,
                           .origin = mountPosition,
                           .aimAngleRadians = utility::angleFromDirection(displacement).asRadians()};
    }

    // Searches outwards in growing squares, so a close enemy is found without walking
    // every entity. Auto turrets only aim at what is on screen.
    std::optional<sf::Vector2f> TurretSystem::findNearestEnemy(const ecs::Entity player, const sf::Vector2f origin) const {
        auto& world = getWorld();
        auto& ecs = world.getECS();
        const auto visible = utility::visibleArea(world.getCamera());
        const float maxRadius = std::max({std::abs(origin.x - visible.position.x),
                                          std::abs(origin.x - (visible.position.x + visible.size.x)),
                                          std::abs(origin.y - visible.position.y),
                                          std::abs(origin.y - (visible.position.y + visible.size.y))});
        float radius = std::min(64.f, maxRadius);
        std::optional<sf::Vector2f> closest;
        float closestDistanceSquared = std::numeric_limits<float>::max();
        std::unordered_set<ecs::Entity> checked;

        while (true) {
            for (const auto entity : world.getQuadtree().query(utility::centeredRect(origin, {radius * 2.f, radius * 2.f}))) {
                if (!checked.insert(entity).second || entity == player || !ecs.hasComponent<components::Enemy>(entity)) {
                    continue;
                }
                const auto position = positionOf(ecs, entity);
                if (!position || !visible.contains(*position)) continue;
                if (const float distanceSquared = utility::squaredDistance(*position, origin);
                    distanceSquared < closestDistanceSquared) {
                    closestDistanceSquared = distanceSquared;
                    closest = position;
                }
            }
            if (radius >= maxRadius || (closest && closestDistanceSquared <= radius * radius)) return closest;
            radius = std::min(maxRadius, radius * 2.f);
        }
    }
}
