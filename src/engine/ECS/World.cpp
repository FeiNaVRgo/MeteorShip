//
// Created by ricardo on 17.10.2026.
//
#include "engine/ECS/World.h"

namespace ms::engine {
    World::World(Game& game, sf::RenderWindow& mainWindow, graphics::RenderPipeline& renderPipeline,
                 systems::OpenCLCollisionDetector& collisionDetector)
        : game(game),
          mainWindow(mainWindow),
          renderPipeline(renderPipeline),
          collisionDetector(collisionDetector),
          camera(mainWindow.getDefaultView()) {
        // the chunks under the window, until SpatialIndexSystem first picks them by the camera
        spatialIndex.activate(sf::FloatRect({0.f, 0.f}, sf::Vector2f(mainWindow.getSize())));
    }

    Game& World::getGame() const { return game; }

    void World::clear() {
        ecs.clear();
        eventDispatcher.clear();
        spatialIndex.clear();
        chunks.reset(0, {});
        sectors.clear();
        debugStats.clear();
        camera = mainWindow.getDefaultView();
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

    sf::RenderWindow& World::getMainWindow() const { return mainWindow; }

    graphics::RenderPipeline& World::getRenderPipeline() const { return renderPipeline; }

    systems::OpenCLCollisionDetector& World::getCollisionDetector() const { return collisionDetector; }
}
