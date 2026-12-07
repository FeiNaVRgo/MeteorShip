//
// Created by ricardo on 17.10.2026.
//

#ifndef METEORSHIP_WORLD_H
#define METEORSHIP_WORLD_H

#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <functional>
#include <utility>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>
#include "engine/ECS/ECS.h"
#include "engine/Components/Placement.h"
#include "engine/Events/EventDispatcher.h"
#include "engine/Systems/Spatial/ChunkMap.h"
#include "engine/Systems/Spatial/SectorMap.h"
#include "engine/Systems/Spatial/SpatialIndex.h"
#include "engine/Utility/DebugStats.h"

namespace ms {
    // the game's application class; the engine only hands it back (World::getGame)
    class Game;
}

namespace ms::engine {
    namespace systems {
        class OpenCLCollisionDetector;
    }
    namespace graphics {
        class RenderPipeline;
    }

    class World {
    public:
        using EnemySpawner = std::function<ecs::Entity(const std::string& id, sf::Vector2f position)>;
        // scrap worth `value`, lying for `life` seconds (Pickup::Forever for good)
        using ScrapSpawner = std::function<ecs::Entity(int value, sf::Vector2f position, float life)>;
        // a body from its kind (components::Body)
        using BodySpawner = std::function<ecs::Entity(const std::string& kind, sf::Vector2f position,
                                                      const components::Placement& placement)>;
        // what a loot table gives, lying around `position` for `life` seconds; `tier` in place
        // of the one the table works out (the game's to say what tables and tiers are)
        using LootSpawner = std::function<std::vector<ecs::Entity>(const std::string& table, sf::Vector2f position,
                                                                   std::optional<int> tier, float life)>;

    private:
        // only handed back by getGame(): Game is game code, so the engine never looks inside it
        Game& game;
        sf::RenderWindow& mainWindow;
        graphics::RenderPipeline& renderPipeline;
        systems::OpenCLCollisionDetector& collisionDetector;
        ecs::ECS ecs;
        systems::SpatialIndex spatialIndex;
        // which chunks are loaded and what lives in them; same grid as the spatial index
        systems::ChunkMap chunks{spatialIndex.grid()};
        // the structures placed above the chunks (asteroid fields...); same grid
        systems::SectorMap sectors{spatialIndex.grid()};
        EventDispatcher eventDispatcher;
        // what the player sees; the active chunks of the spatial index are the ones around it
        sf::View camera;
        EnemySpawner enemySpawner;
        ScrapSpawner scrapSpawner;
        BodySpawner bodySpawner;
        LootSpawner lootSpawner;
        utility::DebugStats debugStats;
    public:
        // draw collision outlines, the chunks and their quadtrees; toggled with F1 in the main scene
        bool debugDraw = false;

        World(Game& game, sf::RenderWindow& mainWindow, graphics::RenderPipeline& renderPipeline,
              systems::OpenCLCollisionDetector& collisionDetector);

        [[nodiscard]] Game& getGame() const;
        ecs::ECS& getECS();
        systems::SpatialIndex& getSpatialIndex();
        [[nodiscard]] const systems::SpatialIndex& getSpatialIndex() const;
        systems::ChunkMap& getChunks() { return chunks; }
        [[nodiscard]] const systems::ChunkMap& getChunks() const { return chunks; }
        systems::SectorMap& getSectors() { return sectors; }
        [[nodiscard]] const systems::SectorMap& getSectors() const { return sectors; }
        EventDispatcher& getEventDispatcher();
        sf::View& getCamera();
        [[nodiscard]] const sf::View& getCamera() const;
        [[nodiscard]] sf::RenderWindow& getMainWindow() const;
        [[nodiscard]] systems::OpenCLCollisionDetector& getCollisionDetector() const;
        // the off-screen targets the world is drawn into (see Graphics/RenderPipeline.h)
        [[nodiscard]] graphics::RenderPipeline& getRenderPipeline() const;
        // what systems report on themselves for the F1 overlay
        utility::DebugStats& getDebugStats() { return debugStats; }
        [[nodiscard]] const utility::DebugStats& getDebugStats() const { return debugStats; }

        // Empties the world for a fresh run: every entity, the spatial index, the chunks,
        // queued events and system caches, and puts the camera back on the window's view.
        void clear();

        // the entity is destroyed when the world's queued events are next handed out,
        // so whatever runs before that can still read its components
        void queueRemoval(ecs::Entity entity);

        // Makes an enemy from its definition id at a position (Lua: world:spawn_enemy).
        // The scene that owns the definitions provides it; NullEntity when the id is
        // unknown, the enemy failed to load, or no scene provided one.
        void setEnemySpawner(EnemySpawner spawner) { enemySpawner = std::move(spawner); }
        ecs::Entity spawnEnemy(const std::string& id, const sf::Vector2f position) {
            return enemySpawner ? enemySpawner(id, position) : ecs::NullEntity;
        }

        // Scrap for the shop (Lua: world:spawn_scrap); NullEntity when no scene provided it.
        void setScrapSpawner(ScrapSpawner spawner) { scrapSpawner = std::move(spawner); }
        ecs::Entity spawnScrap(const int value, const sf::Vector2f position, const float life) {
            return scrapSpawner ? scrapSpawner(value, position, life) : ecs::NullEntity;
        }

        // A body of a kind a Lua script defined (Lua: world:spawn_body, see
        // components::Body); NullEntity when the kind is unknown, its make function failed,
        // or no scene provided a spawner.
        void setBodySpawner(BodySpawner spawner) { bodySpawner = std::move(spawner); }
        ecs::Entity spawnBody(const std::string& kind, const sf::Vector2f position,
                              const components::Placement& placement = {}) {
            return bodySpawner ? bodySpawner(kind, position, placement) : ecs::NullEntity;
        }

        // A loot table's roll lying around a position (Lua: world:spawn_loot,
        // chunk:spawn_loot); nothing when the table is unknown, it rolled nothing, or no
        // scene provided a spawner.
        void setLootSpawner(LootSpawner spawner) { lootSpawner = std::move(spawner); }
        std::vector<ecs::Entity> spawnLoot(const std::string& table, const sf::Vector2f position,
                                           const std::optional<int> tier, const float life) {
            return lootSpawner ? lootSpawner(table, position, tier, life) : std::vector<ecs::Entity>{};
        }

        void update(const float deltaTime) {
            ecs.update(deltaTime);
        }

        // adds a system to the world's ECS; nothing is handed back (see ecs::System)
        template<typename T, typename... Args>
        void registerSystem(Args&&... args) {
            ecs.registerSystem<T>(*this, std::forward<Args>(args)...);
        }
    };

    class WorldBox {
        std::vector<std::shared_ptr<World>> worlds;
    public:
        auto& getWorlds() { return worlds; }

        template<typename Component>
        void registerComponent() {
            for (auto const& w : worlds) {
                w->getECS().registerComponent<Component>();
            }
        }
    };
}

#endif //METEORSHIP_WORLD_H
