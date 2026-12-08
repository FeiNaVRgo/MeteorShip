//
// Created by iformat on 10/26/26.
//

#ifndef METEORSHIP_SCENESETTINGS_H
#define METEORSHIP_SCENESETTINGS_H

#include <string>
#include <vector>

#include "game/SceneLogic/Scenes/SceneBase.h"

namespace ms::scene_logic::scenes {
    // Which GPU draws (from the next start), which one runs collision, the volume, and the
    // way to the graphics page. Each change applies at once and is saved to settings.json
    // when the game closes.
    class SceneSettings : public SceneBase {
        // "CPU" first, then every OpenCL GPU; the choice is saved as collision.backend
        std::vector<std::string> collisionOptions;
        // which GPU draws (graphics.gpu), fastest first
        std::vector<std::string> drawingOptions;
        // the GPU drawing now, and whether a restart is needed for the one picked
        std::string rendererNote;
        // pressed in drawUI, carried out in the next update (never while the UI draws)
        bool graphicsPressed = false;
        bool backPressed = false;

        void showRenderer();

    public:
        SceneSettings(Game& game, std::string name);
        void init() override;
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENESETTINGS_H
