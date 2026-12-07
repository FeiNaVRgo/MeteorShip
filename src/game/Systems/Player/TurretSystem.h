#ifndef METEORSHIP_TURRETSYSTEM_H
#define METEORSHIP_TURRETSYSTEM_H

#include <cstdint>
#include <optional>
#include <vector>

#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/ECS/System.h"

namespace ms::engine::components {
    struct Transform;
}
namespace ms::inventory {
    class Inventory;
    class Turret;
}

namespace ms::engine::ui {
    class PointerCapture;
}
namespace ms::systems {
    // The player's turrets: an entity per mounted turret that follows its hardpoint,
    // aims at the mouse (manual), or in automatic mode at what its "target" function
    // picks (else the nearest visible enemy), and fires while the left button is held,
    // unless the click landed on the UI.
    class TurretSystem : public engine::ecs::System {
        struct ShotRequest {
            std::size_t mountIndex;
            engine::ecs::Entity owner;
            sf::Vector2f origin;
            float aimAngleRadians;
        };

        inventory::Inventory& inventory;
        engine::ui::PointerCapture& pointerCapture;
        bool suppressFiringUntilRelease = false;
        std::vector<std::optional<engine::ecs::Entity>> turretEntities;
        // the inventory version the turret sprites were last copied from (M9)
        std::optional<std::uint64_t> spritesForVersion;
        std::vector<ShotRequest> shots;
        std::vector<engine::ecs::Entity> ships;

        bool isFiring();
        // one entity per mounted turret, with the turret's icon as its sprite
        void synchronizeTurretEntities();
        void updateTurretSprite(engine::ecs::Entity entity, const sf::Sprite* icon);
        // how fast the ship's turrets cool down and fill with mana (its pilot's
        // fire_rate and mana_recharge; 1 without a pilot)
        struct Rates {
            float cooldown = 1.f;
            float mana = 1.f;
        };
        // Places, aims and maybe fires one mounted turret. Looks the ship's components up
        // itself: a Lua target function may add entities, which moves components.
        std::optional<ShotRequest> updateTurret(engine::ecs::Entity player, std::size_t mountIndex, sf::Vector2f mouseTarget,
                                                float elapsedTime, bool firing, Rates rates);
        // what the turret aims at: the mouse, its target function's pick, or the nearest enemy
        [[nodiscard]] std::optional<sf::Vector2f> aimPoint(const inventory::Turret& turret, engine::ecs::Entity player,
                                                           sf::Vector2f mountPosition, sf::Vector2f mouseTarget) const;

    public:
        TurretSystem(inventory::Inventory& inventory, engine::ui::PointerCapture& ui) : inventory(inventory), pointerCapture(ui) {}

        void update(float elapsedTime) override;
        void reset() override;
    };
}

#endif //METEORSHIP_TURRETSYSTEM_H
