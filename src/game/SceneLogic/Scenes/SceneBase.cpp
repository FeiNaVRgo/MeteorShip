#include "game/SceneLogic/Scenes/SceneBase.h"

#include <utility>

#include "game/Game.h"

namespace ms::scene_logic::scenes {
    SceneBase::SceneBase(Game& game, std::string name)
        : name(std::move(name)), game(game),
          world(std::make_shared<engine::World>(game, game.getMainWindow(), game.getRenderPipeline(),
                                                game.getCollisionDetector())) {}

    std::function<void()> SceneBase::goTo(std::string scene) const {
        return [&game = game, scene = std::move(scene)] { game.getSceneManager().changeScene(scene); };
    }
}
