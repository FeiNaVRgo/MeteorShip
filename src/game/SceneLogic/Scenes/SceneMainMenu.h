#ifndef METEORSHIP_SCENEMAINMENU_H
#define METEORSHIP_SCENEMAINMENU_H

#include "game/SceneLogic/Scenes/SceneBase.h"

namespace ms::scene_logic::scenes {
    // the title screen: play, settings, exit
    class SceneMainMenu : public SceneBase {
    public:
        SceneMainMenu(Game& game, std::string name);
    };
}

#endif //METEORSHIP_SCENEMAINMENU_H
