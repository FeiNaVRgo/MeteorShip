//
// Created by ricardo on 17.10.2026.
//

#ifndef METEORSHIP_WORLD_H
#define METEORSHIP_WORLD_H

#include <memory>
#include <string>
#include <functional>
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
    public:
        using EnemySpawner = std::function<ecs::Entity(const std::string& id, sf::Vector2f position)>;

    private:
        Game& game;
        ecs::ECS ecs;
        systems::Quadtree m_quadtree;
        EventDispatcher eventDispatcher;
        // what the player sees; the spatial index and projectile culling are centred on it
        sf::View camera;
        EnemySpawner enemySpawner;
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

        // Makes an enemy from its definition id at a position (Lua: world:spawn_enemy).
        // The scene that owns the definitions provides it; NullEntity when the id is
        // unknown, the enemy failed to load, or no scene provided one.
        void setEnemySpawner(EnemySpawner spawner) { enemySpawner = std::move(spawner); }
        ecs::Entity spawnEnemy(const std::string& id, const sf::Vector2f position) {
            return enemySpawner ? enemySpawner(id, position) : ecs::NullEntity;
        }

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
