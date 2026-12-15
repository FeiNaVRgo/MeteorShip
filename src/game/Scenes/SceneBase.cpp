#include "game/Scenes/SceneBase.h"

#include <utility>

#include "game/Game.h"

namespace ms::scenes {
    SceneBase::SceneBase(Game& game, std::string name)
        : Scene(std::move(name), game.makeWorld()), game(game) {}

    std::function<void()> SceneBase::goTo(std::string scene) const {
        return [&game = game, scene = std::move(scene)] { game.getSceneManager().changeScene(scene); };
    }
}
