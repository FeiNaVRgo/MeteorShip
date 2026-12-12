#ifndef METEORSHIP_SCENESCREEN_H
#define METEORSHIP_SCENESCREEN_H

// A scene that is one view (UI_SCREENS.md): assets/screens/<name>.xml and its controller,
// ui.controller("<name>", ...) in scripts/lua/ui/<name>.lua. The scene's name is the view's.
// It has no C++ of its own: a new menu is a view file and a controller.

#include <string>

#include "game/SceneLogic/Scenes/SceneBase.h"
#include "game/UI/Graph/Stage.h"

namespace ms::scene_logic::scenes {
    class SceneScreen : public SceneBase {
        ui::graph::Stage::ViewId view = 0;

    public:
        SceneScreen(Game& game, std::string name);

        // the view shows while the scene is the current one
        void init() override;
        void destroy() override;
    };
}

#endif //METEORSHIP_SCENESCREEN_H
