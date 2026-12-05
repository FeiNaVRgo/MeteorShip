#ifndef METEORSHIP_ENTITYFACTORY_H
#define METEORSHIP_ENTITYFACTORY_H

// Builds the game's entities from their definitions: the player ship, enemies, and
// the pickups enemies drop. Scenes say what and where; this says which components.

#include <memory>
#include <optional>
#include <string>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Components/Obstacle.h"
#include "game/Components/Pickup.h"
#include "game/Content/Definitions.h"
#include "engine/ECS/Entity.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

namespace ms::engine {
    class World;
}

namespace ms {
    class Game;
}

namespace ms::scene_logic {
    class Catalog;

    class EntityFactory {
        Game& game;
        std::shared_ptr<engine::World> world;
        const Catalog& catalog;

        // an item pickup drawn as its icon, or as a diamond in `fallback` without one
        engine::ecs::Entity spawnItemPickup(components::Pickup pickup, sf::Vector2f position,
                                    const std::optional<sf::Sprite>& icon, sf::Color fallback);
        // the definition's light and own action effects, when it has them
        void attachLook(engine::ecs::Entity entity, const std::optional<engine::components::Light>& light,
                        const std::shared_ptr<const content::ActionTable>& effects);

    public:
        EntityFactory(Game& game, std::shared_ptr<engine::World> world, const Catalog& catalog)
            : game(game), world(std::move(world)), catalog(catalog) {}

        engine::ecs::Entity createPlayer(const content::ShipDefinition& ship, sf::Vector2f position);

        // facing: a point the enemy turns its nose to. A half-built enemy is destroyed
        // again before the error goes on, so a broken one never stalls a wave.
        engine::ecs::Entity createEnemy(const content::EnemyDefinition& definition, sf::Vector2f position,
                                float healthScale = 1.f, std::optional<sf::Vector2f> facing = std::nullopt);

        // A rock lying in space (assets/entities/obstacles): drawn and shaped from its
        // definition and placement.seed (0 picks a seed from the run's random stream), so
        // the same seed makes the same rock.
        engine::ecs::Entity createObstacle(const content::ObstacleDefinition& definition, sf::Vector2f position,
                                   engine::components::ObstaclePlacement placement = {});

        // What a killed enemy leaves at `position`: its scrap, and with its drop chance
        // one of its loot spells, lying in space for a while. A loot id that names no
        // spell is logged once and nothing is dropped for it.
        void dropLoot(const content::EnemyDefinition& enemy, sf::Vector2f position);
        // What a destroyed rock leaves at `position`: as much scrap as there was rock, and
        // the smaller rocks it splits into, flying apart. The rock is still in the world.
        void breakObstacle(engine::ecs::Entity obstacle, sf::Vector2f position);
        // A spell or turret lying in space, as it is (uses left, a turret's spells), picked
        // up with E. velocity: thrown items glide out; life: seconds until it vanishes.
        engine::ecs::Entity spawnItem(inventory::Spell spell, sf::Vector2f position, sf::Vector2f velocity = {},
                              float life = components::Pickup::Forever);
        engine::ecs::Entity spawnItem(inventory::Turret turret, sf::Vector2f position, sf::Vector2f velocity = {},
                              float life = components::Pickup::Forever);
        // a gold diamond worth `value` scrap, a bit off `position`; life: seconds until it vanishes
        engine::ecs::Entity spawnScrap(int value, sf::Vector2f position, float life = components::Pickup{}.lifeLeft);
    };
}

#endif //METEORSHIP_ENTITYFACTORY_H
