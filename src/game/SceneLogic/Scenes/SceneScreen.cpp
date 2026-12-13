#include "game/SceneLogic/Scenes/SceneScreen.h"

#include <utility>

#include "game/Game.h"
#include "game/Screens/Ui.h"

namespace ms::scene_logic::scenes {
    SceneScreen::SceneScreen(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    void SceneScreen::init() { view = game.getUi().show(getName()); }

    void SceneScreen::destroy() {
        game.getUi().hide(view);
        view = 0;
    }
}
