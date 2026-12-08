//
// Created by iformat on 10/25/26.
//

#include "game/SceneLogic/Scenes/SceneMainMenu.h"

#include <string>
#include <utility>

#include "game/Game.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
    SceneMainMenu::SceneMainMenu(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    void SceneMainMenu::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        switch (std::exchange(pressed, ui::MainMenuChoice::None)) {
            // a run starts with choosing a save file, a run slot and who flies
            case ui::MainMenuChoice::Play: game.getSceneManager().changeScene("save_files"); break;
            case ui::MainMenuChoice::Settings: game.getSceneManager().changeScene("settings"); break;
            // closes after the current frame, like Escape and the window's close button
            case ui::MainMenuChoice::Exit: game.requestClose(); break;
            case ui::MainMenuChoice::None: break;
        }
    }

    void SceneMainMenu::drawUI(ui::Ui& ui) {
        if (const auto choice = ui.mainMenu(); choice != ui::MainMenuChoice::None) pressed = choice;
    }
}
