#ifndef METEORSHIP_SCENEBASE_H
#define METEORSHIP_SCENEBASE_H

#include <functional>
#include <memory>
#include <string>

#include "engine/ECS/World.h"

namespace ms {
    class Game;
}

namespace ms::screens {
    class Ui;
}

namespace ms::scene_logic::scenes {
    // A screen of the game with its own world. The scene manager calls init() when it
    // becomes current and destroy() when another one takes over. Its UI is drawn with the
    // game's one screens::Ui (drawUI): the scene hands it what to show and gets back what was
    // pressed, which it carries out in its next update.
    class SceneBase {
        std::string name;

    protected:
        Game& game;
        std::shared_ptr<engine::World> world;

        // a button action that switches to another scene
        [[nodiscard]] std::function<void()> goTo(std::string scene) const;

    public:
        SceneBase(Game& game, std::string name);
        virtual ~SceneBase() = default;
        SceneBase(const SceneBase&) = delete;
        SceneBase& operator=(const SceneBase&) = delete;

        [[nodiscard]] const std::string& getName() const { return name; }
        [[nodiscard]] std::shared_ptr<engine::World> getWorld() const { return world; }
        // the scene's screens, every frame after its update
        virtual void drawUI(screens::Ui&) {}

        virtual void init() {}
        virtual void destroy() {}
        // steps the scene's world; menus have nothing else to do
        virtual void update(const float elapsedTime) { world->getECS().update(elapsedTime); }
    };
}

#endif //METEORSHIP_SCENEBASE_H
