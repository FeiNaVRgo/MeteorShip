//
// Created by ricardo on 17.10.2026.
//
#include "World.h"
#include "Game.h"
#include "Systems/Physics/OpenCLCollisionDetector.h"

namespace ms {
    World::World(Game& game)
        : game(game),
          camera(game.getMainWindow().getDefaultView()) {
        // the chunks under the window, until SpatialIndexSystem first picks them by the camera
        spatialIndex.activate(sf::FloatRect({0.f, 0.f}, sf::Vector2f(game.getMainWindow().getSize())));
        // an unloaded chunk's entities leave like any other removal, so listeners hear of it
        chunks.setRemover([this](const ecs::Entity entity) { queueRemoval(entity); });
    }

    Game& World::getGame() const { return game; }

    void World::clear() {
        ecs.clear();
        eventDispatcher.clear();
        spatialIndex.clear();
        chunks.reset(0, {});
        camera = game.getMainWindow().getDefaultView();
    }

    void World::queueRemoval(const ecs::Entity entity) {
        eventDispatcher.push(Event::RemoveEntity(entity));
    }

    ecs::ECS& World::getECS() { return ecs; }

    systems::SpatialIndex& World::getSpatialIndex() { return spatialIndex; }

    const systems::SpatialIndex& World::getSpatialIndex() const { return spatialIndex; }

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
