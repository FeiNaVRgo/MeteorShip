#include "game/Scenes/SceneBase.h"

#include <utility>

#include "game/Game.h"

namespace ms::scenes {
    SceneBase::SceneBase(Game& game, std::string name)
        : name(std::move(name)), game(game),
          world(std::make_shared<engine::World>(game.getMainWindow(), game.getRenderPipeline())) {
        game.provideServices(*world);
    }

    std::function<void()> SceneBase::goTo(std::string scene) const {
        return [&game = game, scene = std::move(scene)] { game.getSceneManager().changeScene(scene); };
    }
}
