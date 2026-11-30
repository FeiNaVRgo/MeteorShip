//
// Created by ricardo on 17.10.2026.
//
#include "World.h"
#include "Game.h"
#include "Systems/Physics/OpenCLCollisionDetector.h"

namespace ms {
    World::World(Game& game)
        : game(game),
          m_quadtree({{0.f, 0.f}, {
              static_cast<float>(game.getMainWindow().getSize().x),
              static_cast<float>(game.getMainWindow().getSize().y)}}),
          camera(game.getMainWindow().getDefaultView()) {}

    Game& World::getGame() const { return game; }

    void World::clear() {
        ecs.clear();
        eventDispatcher.clear();
        m_quadtree.clear();
        camera = game.getMainWindow().getDefaultView();
    }

    void World::queueRemoval(const ecs::Entity entity) {
        eventDispatcher.push(Event::RemoveEntity(entity));
    }

    ecs::ECS& World::getECS() { return ecs; }

    systems::Quadtree& World::getQuadtree() { return m_quadtree; }

    EventDispatcher& World::getEventDispatcher() { return eventDispatcher; }

    sf::View& World::getCamera() { return camera; }

    const sf::View& World::getCamera() const { return camera; }

    sf::RenderWindow& World::getMainWindow() const {
        return game.getMainWindow();
    }

    graphics::RenderPipeline& World::getRenderPipeline() const {
        return game.getRenderPipeline();
    }

    systems::OpenCLCollisionDetector& World::getCollisionDetector() const {
        return game.getCollisionDetector();
    }
}
