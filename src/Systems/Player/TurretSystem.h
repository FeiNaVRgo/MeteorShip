#ifndef METEORSHIP_TURRETSYSTEM_H
#define METEORSHIP_TURRETSYSTEM_H

#include <cstdint>
#include <optional>
#include <vector>

#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Vector2.hpp>

#include "ECS/Entity.h"
#include "ECS/System.h"

namespace ms::components {
    struct Transform;
}

namespace ms::inventory {
    class Inventory;
}

namespace ms::ui {
    class PointerCapture;
}

namespace ms::systems {
    // The player's turrets: an entity per mounted turret that follows its hardpoint,
    // aims at the mouse (manual) or the nearest visible enemy (automatic), and fires
    // while the left button is held, unless the click landed on the UI.
    class TurretSystem : public ecs::System {
        struct ShotRequest {
            std::size_t mountIndex;
            ecs::Entity owner;
            sf::Vector2f origin;
            float aimAngleRadians;
        };

        inventory::Inventory& inventory;
        ui::PointerCapture& pointerCapture;
        bool suppressFiringUntilRelease = false;
        std::vector<std::optional<ecs::Entity>> turretEntities;
        // the inventory version the turret sprites were last copied from (M9)
        std::optional<std::uint64_t> spritesForVersion;
        std::vector<ShotRequest> shots;

        bool isFiring();
        // one entity per mounted turret, with the turret's icon as its sprite
        void synchronizeTurretEntities();
        void updateTurretSprite(ecs::Entity entity, const sf::Sprite* icon);
        std::optional<ShotRequest> updateTurret(ecs::Entity player, const components::Transform& playerTransform,
                                                sf::Vector2f spriteOrigin, sf::Vector2f mountOffset,
                                                std::size_t mountIndex, sf::Vector2f mouseTarget, float elapsedTime,
                                                bool firing);
        [[nodiscard]] std::optional<sf::Vector2f> findNearestEnemy(ecs::Entity player, sf::Vector2f origin) const;

    public:
        TurretSystem(inventory::Inventory& inventory, ui::PointerCapture& ui) : inventory(inventory), pointerCapture(ui) {}

        void update(float elapsedTime) override;
        void reset() override;
    };
}

#endif //METEORSHIP_TURRETSYSTEM_H
