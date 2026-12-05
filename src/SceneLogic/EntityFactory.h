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

#include "Components/Obstacle.h"
#include "Components/Pickup.h"
#include "Content/Definitions.h"
#include "ECS/Entity.h"
#include "Inventory/Spell.h"
#include "Inventory/Turret.h"

namespace ms {
    class Game;
    class World;
}

namespace ms::scene_logic {
    class Catalog;

    class EntityFactory {
        Game& game;
        std::shared_ptr<World> world;
        const Catalog& catalog;

        // an item pickup drawn as its icon, or as a diamond in `fallback` without one
        ecs::Entity spawnItemPickup(components::Pickup pickup, sf::Vector2f position,
                                    const std::optional<sf::Sprite>& icon, sf::Color fallback);
        // the definition's light and own action effects, when it has them
        void attachLook(ecs::Entity entity, const std::optional<components::Light>& light,
                        const std::shared_ptr<const content::ActionTable>& effects);

    public:
        EntityFactory(Game& game, std::shared_ptr<World> world, const Catalog& catalog)
            : game(game), world(std::move(world)), catalog(catalog) {}

        ecs::Entity createPlayer(const content::ShipDefinition& ship, sf::Vector2f position);

        // facing: a point the enemy turns its nose to. A half-built enemy is destroyed
        // again before the error goes on, so a broken one never stalls a wave.
        ecs::Entity createEnemy(const content::EnemyDefinition& definition, sf::Vector2f position,
                                float healthScale = 1.f, std::optional<sf::Vector2f> facing = std::nullopt);

        // A rock lying in space (assets/entities/obstacles): drawn and shaped from its
        // definition and placement.seed (0 picks a seed from the run's random stream), so
        // the same seed makes the same rock.
        ecs::Entity createObstacle(const content::ObstacleDefinition& definition, sf::Vector2f position,
                                   components::ObstaclePlacement placement = {});

        // an enemy's loot: the spell lying in space for a while; unknown ids are logged
        // once and nothing is spawned
        void spawnSpellPickup(const std::string& spellId, sf::Vector2f position);
        // A spell or turret lying in space, as it is (uses left, a turret's spells), picked
        // up with E. velocity: thrown items glide out; life: seconds until it vanishes.
        ecs::Entity spawnItem(inventory::Spell spell, sf::Vector2f position, sf::Vector2f velocity = {},
                              float life = components::Pickup::Forever);
        ecs::Entity spawnItem(inventory::Turret turret, sf::Vector2f position, sf::Vector2f velocity = {},
                              float life = components::Pickup::Forever);
        // a gold diamond worth `value` scrap, a bit off `position`; life: seconds until it vanishes
        ecs::Entity spawnScrap(int value, sf::Vector2f position, float life = components::Pickup{}.lifeLeft);
    };
}

#endif //METEORSHIP_ENTITYFACTORY_H
