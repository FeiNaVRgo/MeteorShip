#ifndef METEORSHIP_SCENEMAINMENU_H
#define METEORSHIP_SCENEMAINMENU_H

#include "game/SceneLogic/Scenes/SceneBase.h"
#include "game/UI/UiViews.h"

namespace ms::scene_logic::scenes {
    // the title screen: play, settings, exit
    class SceneMainMenu : public SceneBase {
        // pressed in drawUI, carried out in the next update (never while the UI draws)
        ui::MainMenuChoice pressed = ui::MainMenuChoice::None;

    public:
        SceneMainMenu(Game& game, std::string name);

        void init() override { pressed = ui::MainMenuChoice::None; }
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENEMAINMENU_H
