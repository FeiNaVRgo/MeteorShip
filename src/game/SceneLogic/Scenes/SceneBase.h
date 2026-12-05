#ifndef METEORSHIP_SCENEBASE_H
#define METEORSHIP_SCENEBASE_H

#include <functional>
#include <memory>
#include <string>

#include "engine/ECS/World.h"
#include "engine/UI/UI.h"

namespace ms {
    class Game;
}

struct nk_context;

namespace ms::scene_logic::scenes {
    // A screen of the game with its own world and UI. The scene manager calls init()
    // when it becomes current and destroy() when another one takes over.
    class SceneBase {
        std::string name;

    protected:
        Game& game;
        std::shared_ptr<engine::World> world;
        engine::ui::UI ui;

        // the red nine-slice look every menu button uses
        [[nodiscard]] nk_style_button menuButtonSkin() const;
        // a button action that switches to another scene
        [[nodiscard]] std::function<void()> goTo(std::string scene) const;

    public:
        SceneBase(Game& game, std::string name);
        virtual ~SceneBase() = default;
        SceneBase(const SceneBase&) = delete;
        SceneBase& operator=(const SceneBase&) = delete;

        [[nodiscard]] const std::string& getName() const { return name; }
        [[nodiscard]] std::shared_ptr<engine::World> getWorld() const { return world; }
        // the scene's UI tree; scenes with their own panels (HUD, pause...) draw them on top
        virtual void drawUI(nk_context* ctx);

        virtual void init() {}
        virtual void destroy() {}
        // steps the scene's world; menus have nothing else to do
        virtual void update(const float elapsedTime) { world->getECS().update(elapsedTime); }
    };
}

#endif //METEORSHIP_SCENEBASE_H
