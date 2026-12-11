#ifndef METEORSHIP_SCENESCREEN_H
#define METEORSHIP_SCENESCREEN_H

// A scene that is one XML + Lua screen (UI_SCREENS.md): the layout is
// assets/screens/<name>.xml, the data and what its controls do are the script's
// ui.screen("<name>", ...) in scripts/lua/ui/<name>.lua. The scene's name is the screen's.
// It has no C++ of its own: a new menu is a layout and a script.

#include <string>

#include "game/SceneLogic/LuaScreen.h"
#include "game/SceneLogic/Scenes/SceneBase.h"

namespace ms::scene_logic::scenes {
    class SceneScreen : public SceneBase {
        LuaScreen screen;

    public:
        SceneScreen(Game& game, std::string name);

        void init() override { screen.open(); }
        void destroy() override { screen.close(); }
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override { screen.draw(ui); }
    };
}

#endif //METEORSHIP_SCENESCREEN_H
