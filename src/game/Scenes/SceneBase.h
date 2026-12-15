#ifndef METEORSHIP_SCENEBASE_H
#define METEORSHIP_SCENEBASE_H

#include <functional>
#include <string>

#include "engine/Scenes/Scene.h"

namespace ms {
    class Game;
}

namespace ms::scenes {
    // A screen of the game with its own world (engine/Scenes/Scene.h), with the Game at
    // hand. Its UI is drawn with the game's one screens::Ui (drawUI, game.getUi()): the
    // scene hands it what to show and gets back what was pressed, which it carries out in
    // its next update.
    class SceneBase : public engine::scenes::Scene {
    protected:
        Game& game;

        // a button action that switches to another scene
        [[nodiscard]] std::function<void()> goTo(std::string scene) const;

    public:
        // its world is made by the game (Game::makeWorld), with the game's services
        SceneBase(Game& game, std::string name);
    };
}

#endif //METEORSHIP_SCENEBASE_H
