#ifndef METEORSHIP_ENTITYFACTORY_H
#define METEORSHIP_ENTITYFACTORY_H

// Builds the game's entities from their definitions: the player ship, enemies, and
// the pickups enemies drop. Scenes say what and where; this says which components.

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "game/Inventory/Pickup.h"
#include "game/Content/Definitions.h"
#include "engine/ECS/Entity.h"
#include "game/Inventory/Item.h"
#include "game/Run/Loot.h"

namespace ms::engine {
    class World;
}
namespace ms::engine::spatial {
    class EntityMakers;
}

namespace ms {
    class Game;
}

namespace ms::content {
    class Catalog;

    class EntityFactory {
        Game& game;
        std::shared_ptr<engine::World> world;
        const Catalog& catalog;

        // what any craft has on top of its body (a ship, an enemy), when its definition gives it:
        // its light, its own action effects, its resistances and its on_damage
        void attachCraft(engine::ecs::Entity entity, const content::CraftDefinition& craft);

    public:
        EntityFactory(Game& game, std::shared_ptr<engine::World> world, const Catalog& catalog)
            : game(game), world(std::move(world)), catalog(catalog) {}

        // Registers how it makes enemies, scrap and items (world::recipe_kind), for everything
        // that asks for them by recipe. The makers use this factory, so it must outlive them.
        void registerMakers(engine::spatial::EntityMakers& makers);

        engine::ecs::Entity createPlayer(const content::ShipDefinition& ship, sf::Vector2f position);

        // facing: a point the enemy turns its nose to. A half-built enemy is destroyed
        // again before the error goes on, so a broken one never stalls a wave.
        engine::ecs::Entity createEnemy(const content::EnemyDefinition& definition, sf::Vector2f position,
                                float healthScale = 1.f, std::optional<sf::Vector2f> facing = std::nullopt);

        // What a killed enemy leaves at `position`: its scrap, and what its loot table gives
        // (rolled in `context`, with the enemy's drop_chance in place of the table's when it
        // has one), lying in space for a while.
        void dropLoot(const content::EnemyDefinition& enemy, sf::Vector2f position, const run::LootContext& context);
        // A table's roll, lying around `position`: spells and turrets to pick up with E,
        // scrap to fly over. life: seconds until they vanish. Returns what it made.
        std::vector<engine::ecs::Entity> spawnLoot(const std::string& table, sf::Vector2f position,
                                                   const run::LootContext& context, float life);
        std::vector<engine::ecs::Entity> spawnDrops(const std::vector<run::LootDrop>& drops, sf::Vector2f position, float life);
        // A spell or turret lying in space, as it is (uses left, a turret's spells), picked
        // up with E. velocity: thrown items glide out; life: seconds until it vanishes.
        // It is drawn as its icon, or as a diamond in its kind's colour without one.
        // It and scrap are members of the chunk under them (when that one is filled), so
        // they are frozen, stored and saved with it.
        engine::ecs::Entity spawnItem(inventory::Item item, sf::Vector2f position, sf::Vector2f velocity = {},
                                      float life = inventory::Pickup::Forever);
        // a gold diamond worth `value` scrap, a bit off `position`; life: seconds until it vanishes
        engine::ecs::Entity spawnScrap(int value, sf::Vector2f position, float life = inventory::Pickup{}.lifeLeft);
    };
}

#endif //METEORSHIP_ENTITYFACTORY_H
