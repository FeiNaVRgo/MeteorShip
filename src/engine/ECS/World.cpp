//
// Created by ricardo on 17.10.2026.
//
#include "engine/ECS/World.h"

namespace ms::engine {
    World::World(sf::RenderWindow& mainWindow, graphics::RenderPipeline& renderPipeline, const WorldConfig& config)
        : config(config),
          mainWindow(mainWindow),
          renderPipeline(renderPipeline),
          camera(mainWindow.getDefaultView()) {
        // the chunks under the window, until SpatialIndexSystem first picks them by the camera
        spatialIndex.activate(sf::FloatRect({0.f, 0.f}, sf::Vector2f(mainWindow.getSize())));
    }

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

    spatial::SpatialIndex& World::getSpatialIndex() { return spatialIndex; }

    const spatial::SpatialIndex& World::getSpatialIndex() const { return spatialIndex; }

    EventDispatcher& World::getEventDispatcher() { return eventDispatcher; }

    sf::View& World::getCamera() { return camera; }

    const sf::View& World::getCamera() const { return camera; }

    sf::RenderWindow& World::getMainWindow() const { return mainWindow; }

    graphics::RenderPipeline& World::getRenderPipeline() const { return renderPipeline; }
}
