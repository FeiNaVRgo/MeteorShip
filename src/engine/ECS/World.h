//
// Created by ricardo on 17.10.2026.
//

#ifndef METEORSHIP_WORLD_H
#define METEORSHIP_WORLD_H

#include <memory>
#include <utility>
#include <vector>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>
#include "engine/ECS/ECS.h"
#include "engine/Events/EventBus.h"
#include "engine/Events/EventDispatcher.h"
#include "engine/Spatial/ChunkMap.h"
#include "engine/Spatial/SectorMap.h"
#include "engine/Spatial/SpatialIndex.h"
#include "engine/Core/DebugStats.h"
#include "engine/Core/Services.h"

namespace ms::engine {
    namespace graphics {
        class RenderPipeline;
    }

    // How a world's space is cut up and streamed. The defaults suit open space flown
    // through at speed (MeteorShip); a game of small rooms wants smaller chunks.
    struct WorldConfig {
        float chunkSize = spatial::SpatialIndex::DefaultChunkSize; // px, a chunk's side
        spatial::QuadtreeLimits quadtree;   // when an active chunk's quadtree splits a node
        spatial::ChunkMapConfig chunks;     // rings, chunks filled per step, group size
        int sectorSide = spatial::SectorMap::DefaultSectorSide;         // chunks across a sector
        int structureReach = spatial::SectorMap::DefaultStructureReach; // chunks a structure reaches
    };

    class World {
        WorldConfig config;
        sf::RenderWindow& mainWindow;
        graphics::RenderPipeline& renderPipeline;
        // what the game hands its systems and scripts by type (see Core/Services.h): its
        // assets, audio and Lua state, its own spawners and tables. Kept by clear().
        core::Services services;
        ecs::ECS ecs;
        spatial::SpatialIndex spatialIndex{config.chunkSize, config.quadtree};
        // which chunks are loaded and what lives in them; same grid as the spatial index
        spatial::ChunkMap chunks{spatialIndex.grid(), config.chunks};
        // the structures placed above the chunks (asteroid fields...); same grid
        spatial::SectorMap sectors{spatialIndex.grid(), config.sectorSide, config.structureReach};
        EventDispatcher eventDispatcher;
        // what reacts the moment an event is raised (raise): a game's effects. Kept by clear().
        EventBus reactions;
        // what the player sees; the active chunks of the spatial index are the ones around it
        sf::View camera;
        core::DebugStats debugStats;
    public:
        // draw collision outlines, the chunks and their quadtrees; toggled with F1 in the main scene
        bool debugDraw = false;

        World(sf::RenderWindow& mainWindow, graphics::RenderPipeline& renderPipeline, const WorldConfig& config = {});

        [[nodiscard]] const WorldConfig& getConfig() const { return config; }

        core::Services& getServices() { return services; }
        [[nodiscard]] const core::Services& getServices() const { return services; }
        // the T the game provided (getServices().get<T>()); throws when it provided none
        template<typename T>
        [[nodiscard]] T& service() const { return services.get<T>(); }

        ecs::ECS& getECS();
        spatial::SpatialIndex& getSpatialIndex();
        [[nodiscard]] const spatial::SpatialIndex& getSpatialIndex() const;
        spatial::ChunkMap& getChunks() { return chunks; }
        [[nodiscard]] const spatial::ChunkMap& getChunks() const { return chunks; }
        spatial::SectorMap& getSectors() { return sectors; }
        [[nodiscard]] const spatial::SectorMap& getSectors() const { return sectors; }
        EventDispatcher& getEventDispatcher();
        // what raise() tells at once; a game subscribes its effects here (subscribeAll)
        EventBus& getReactions() { return reactions; }

        // Raises an event: what reacts at once (getReactions(): a game's effects) runs now,
        // while everything the event names is still there, then the event is queued for
        // the bus, which hands it out after the step (Lua's listeners, the scene). A
        // reaction may add entities, so raise an event that has effects outside a view.
        template<GameEvent E>
        void raise(const E& event) {
            reactions.publish(event);
            eventDispatcher.push(Event(event));
        }

        sf::View& getCamera();
        [[nodiscard]] const sf::View& getCamera() const;
        [[nodiscard]] sf::RenderWindow& getMainWindow() const;
        // the off-screen targets the world is drawn into (see Graphics/RenderPipeline.h)
        [[nodiscard]] graphics::RenderPipeline& getRenderPipeline() const;
        // what systems report on themselves for the F1 overlay
        core::DebugStats& getDebugStats() { return debugStats; }
        [[nodiscard]] const core::DebugStats& getDebugStats() const { return debugStats; }

        // Empties the world for a fresh run: every entity, the spatial index, the chunks,
        // queued events and system caches, and puts the camera back on the window's view.
        void clear();

        // the entity is destroyed when the world's queued events are next handed out,
        // so whatever runs before that can still read its components
        void queueRemoval(ecs::Entity entity);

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
    };
}

#endif //METEORSHIP_WORLD_H
