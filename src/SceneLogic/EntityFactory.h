#ifndef METEORSHIP_ENTITYFACTORY_H
#define METEORSHIP_ENTITYFACTORY_H

// Builds the game's entities from their definitions: the player ship, enemies, and
// the pickups enemies drop. Scenes say what and where; this says which components.

#include <memory>
#include <optional>
#include <string>

#include <SFML/System/Vector2.hpp>

#include "Content/Definitions.h"
#include "ECS/Entity.h"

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

        // a spell lying in space; unknown ids are logged once and nothing is spawned
        void spawnSpellPickup(const std::string& spellId, sf::Vector2f position);
        // a gold diamond worth `value` scrap, a bit off `position`
        void spawnScrap(int value, sf::Vector2f position);
    };
}

#endif //METEORSHIP_ENTITYFACTORY_H
