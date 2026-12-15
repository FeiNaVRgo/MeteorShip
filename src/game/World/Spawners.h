#ifndef METEORSHIP_SPAWNERS_H
#define METEORSHIP_SPAWNERS_H

// How the game makes things when something asks for them by name: Lua's world:spawn_* and
// chunk:spawn_*, structures and chunks made again from their recipes. The scene that owns
// the definitions fills one in and provides it to its world (World::getServices), so the
// engine's World never needs to know what an enemy or scrap is. In a world without one
// (the menus' worlds) nothing is made.

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/ECS/Placement.h"
#include "engine/ECS/World.h"

namespace ms::world {
    struct Spawners {
        // an enemy from its definition id
        std::function<engine::ecs::Entity(const std::string& id, sf::Vector2f position)> enemy;
        // scrap worth `value`, lying for `life` seconds (Pickup::Forever for good)
        std::function<engine::ecs::Entity(int value, sf::Vector2f position, float life)> scrap;
        // a body of a kind a Lua script defined (engine::ecs::Body)
        std::function<engine::ecs::Entity(const std::string& kind, sf::Vector2f position,
                                          const engine::ecs::Placement& placement)> body;
        // what a loot table gives, lying around `position` for `life` seconds; `tier` in place
        // of the one the table works out
        std::function<std::vector<engine::ecs::Entity>(const std::string& table, sf::Vector2f position,
                                                       std::optional<int> tier, float life)> loot;
    };

    // Each makes it through the world's Spawners. NullEntity (or nothing) when the world has
    // none, or none of that sort, the id is unknown, or making it failed.

    inline engine::ecs::Entity spawnEnemy(engine::World& world, const std::string& id, const sf::Vector2f position) {
        const auto* spawners = world.getServices().find<Spawners>();
        return spawners && spawners->enemy ? spawners->enemy(id, position) : engine::ecs::NullEntity;
    }

    inline engine::ecs::Entity spawnScrap(engine::World& world, const int value, const sf::Vector2f position,
                                          const float life) {
        const auto* spawners = world.getServices().find<Spawners>();
        return spawners && spawners->scrap ? spawners->scrap(value, position, life) : engine::ecs::NullEntity;
    }

    inline engine::ecs::Entity spawnBody(engine::World& world, const std::string& kind, const sf::Vector2f position,
                                         const engine::ecs::Placement& placement = {}) {
        const auto* spawners = world.getServices().find<Spawners>();
        return spawners && spawners->body ? spawners->body(kind, position, placement) : engine::ecs::NullEntity;
    }

    inline std::vector<engine::ecs::Entity> spawnLoot(engine::World& world, const std::string& table,
                                                      const sf::Vector2f position, const std::optional<int> tier,
                                                      const float life) {
        const auto* spawners = world.getServices().find<Spawners>();
        return spawners && spawners->loot ? spawners->loot(table, position, tier, life)
                                          : std::vector<engine::ecs::Entity>{};
    }
}

#endif //METEORSHIP_SPAWNERS_H
