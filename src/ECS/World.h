//
// Created by ricardo on 17.10.2026.
//

#ifndef METEORSHIP_WORLD_H
#define METEORSHIP_WORLD_H

#include <memory>
#include <utility>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>
#include "ECS.h"
#include "Events/EventDispatcher.h"
#include "Systems/Spatial/Quadtree.h"

namespace ms {
    class Game;
    namespace systems {
        class OpenCLCollisionDetector;
    }
    namespace graphics {
        class RenderPipeline;
    }

    class World {
        Game& game;
        ecs::ECS ecs;
        systems::Quadtree m_quadtree;
        EventDispatcher eventDispatcher;
        // what the player sees; the spatial index and projectile culling are centred on it
        sf::View camera;
    public:
        // draw collision outlines and the quadtree; toggled with F1 in the main scene
        bool debugDraw = false;

        explicit World(Game& game);

        [[nodiscard]] Game& getGame() const;
        ecs::ECS& getECS();
        systems::Quadtree& getQuadtree();
        EventDispatcher& getEventDispatcher();
        sf::View& getCamera();
        [[nodiscard]] const sf::View& getCamera() const;
        [[nodiscard]] sf::RenderWindow& getMainWindow() const;
        [[nodiscard]] systems::OpenCLCollisionDetector& getCollisionDetector() const;
        // the off-screen targets the world is drawn into (see Graphics/RenderPipeline.h)
        [[nodiscard]] graphics::RenderPipeline& getRenderPipeline() const;

        // Empties the world for a fresh run: every entity, the spatial index, queued
        // events and system caches, and puts the camera back on the window's view.
        void clear();

        // the entity is destroyed when the world's queued events are next handed out,
        // so whatever runs before that can still read its components
        void queueRemoval(ecs::Entity entity);

        void update(const float deltaTime) {
            ecs.update(deltaTime);
        }

        template<typename T, typename... Args>
        T& registerSystem(Args&&... args) {
            return ecs.registerSystem<T>(*this, std::forward<Args>(args)...);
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
