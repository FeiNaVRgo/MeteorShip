//
// Created by iformat on 10/26/26.
//

#ifndef METEORSHIP_SCENESETTINGS_H
#define METEORSHIP_SCENESETTINGS_H

#include "game/SceneLogic/Scenes/SceneBase.h"

namespace ms::scene_logic::scenes {
    class SceneSettings : public SceneBase {
        // the collision backend dropdown, owned by ui.root
        engine::ui::UINode* collisionDropdown = nullptr;
        // points the dropdown at the backend really in use
        void showActiveCollisionBackend();

    public:
        SceneSettings(Game& game, std::string name);

        void init() override;
    };
}

#endif //METEORSHIP_SCENESETTINGS_H
