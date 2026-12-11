#include "game/SceneLogic/Scenes/SceneScreen.h"

#include <utility>

#include "game/Game.h"

namespace ms::scene_logic::scenes {
    SceneScreen::SceneScreen(Game& game, std::string name) : SceneBase(game, name), screen(game.getScripts(), std::move(name)) {}

    void SceneScreen::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        screen.update(elapsedTime, [this] { return game.getSceneManager().getCurrentScene() == this; });
    }
}
