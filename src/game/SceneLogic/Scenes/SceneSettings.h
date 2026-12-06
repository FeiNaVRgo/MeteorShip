//
// Created by iformat on 10/26/26.
//

#ifndef METEORSHIP_SCENESETTINGS_H
#define METEORSHIP_SCENESETTINGS_H

#include <string>

#include "game/SceneLogic/Scenes/SceneBase.h"

namespace ms::scene_logic::scenes {
    class SceneSettings : public SceneBase {
        // the collision backend dropdown, owned by ui.root
        engine::ui::UINode* collisionDropdown = nullptr;
        // points the dropdown at the backend really in use
        void showActiveCollisionBackend();
        // the DRAWING dropdown and the line saying which GPU draws, owned by ui.root
        engine::ui::UINode* drawingDropdown = nullptr;
        engine::ui::UINode* rendererNote = nullptr;
        // graphics.gpu as the game started with it, which decided the GPU in use
        std::string startedWith;
        void showRenderer();

    public:
        SceneSettings(Game& game, std::string name);

        void init() override;
    };
}

#endif //METEORSHIP_SCENESETTINGS_H
