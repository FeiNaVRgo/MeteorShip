//
// Created by iformat on 10/25/26.
//

#include "game/SceneLogic/Scenes/SceneMainMenu.h"
#include "game/Game.h"

#include <functional>
#include <string>
#include <utility>

namespace ms::scene_logic::scenes {
    SceneMainMenu::SceneMainMenu(Game& game, std::string name) : SceneBase(game, std::move(name)) {
        constexpr sf::Vector2f buttonSize{180.f, 52.f};
        constexpr float buttonGap = 14.f;
        const auto skin = menuButtonSkin();
        const auto menuButton = [&](std::string text, std::function<void()> onClick) -> engine::ui::UINode& {
            return ui.root->add(engine::ui::widgets::ButtonWidget{
                .text = std::move(text), .onClick = std::move(onClick), .style = skin}, buttonSize);
        };

        ui.root = std::make_unique<engine::ui::UINode>();
        auto& title = ui.root->add(engine::ui::widgets::LabelWidget{.text = "METEORSHIP", .align = NK_TEXT_CENTERED},
                                   {400.f, 40.f}).alignToParent(engine::ui::Alignment::Center, {0.f, -142.f});
        auto& subtitle = ui.root->add(engine::ui::widgets::LabelWidget{.text = "A SPACE SHOOTER", .align = NK_TEXT_CENTERED},
                                      {400.f, 28.f}).below(title, 5.f);

        // a run starts with choosing a save file, a run slot and who flies
        auto& play = menuButton("PLAY", goTo("save_files")).below(subtitle, 24.f);
        auto& settings = menuButton("SETTINGS", goTo("settings")).below(play, buttonGap);
        // closes after the current frame, like Escape and the window's close button
        menuButton("EXIT", [this] { this->game.requestClose(); }).below(settings, buttonGap);
    }
}
