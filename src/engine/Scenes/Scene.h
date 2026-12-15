#ifndef METEORSHIP_SCENE_H
#define METEORSHIP_SCENE_H

#include <memory>
#include <string>
#include <utility>

#include "engine/ECS/World.h"

namespace ms::engine::scenes {
    // A screen of a game with its own world (a menu, the game itself). The SceneManager
    // calls init() when it becomes the current one and destroy() when another takes over;
    // while it is current, update() every frame, then drawUI(). A game derives its scenes
    // from it (MeteorShip: scenes::SceneBase).
    class Scene {
        std::string name;

    protected:
        std::shared_ptr<World> world;

    public:
        Scene(std::string name, std::shared_ptr<World> world) : name(std::move(name)), world(std::move(world)) {}
        virtual ~Scene() = default;
        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        [[nodiscard]] const std::string& getName() const { return name; }
        [[nodiscard]] std::shared_ptr<World> getWorld() const { return world; }

        virtual void init() {}
        virtual void destroy() {}
        // steps the scene's world; menus have nothing else to do
        virtual void update(const float elapsedTime) { world->getECS().update(elapsedTime); }
        // after update, every frame: what the scene shows over its world (a game's UI)
        virtual void drawUI() {}
    };
}

#endif //METEORSHIP_SCENE_H
