//
// Created by iformat on 10/26/26.
//

#include "SceneSettings.h"

#include "Game.h"
#include "Systems/Physics/OpenCLCollisionDetector.h"

#include <string>
#include <utility>
#include <vector>

namespace ms::scene_logic::scenes {
    SceneSettings::SceneSettings(Game &game, const std::string &name)
        : SceneBase(game, name) {
        const auto buttonStyle = ui::nineSliceButtonStyle(game.getAssetManager().textureMap.at("red_button"));
        ui.root = std::make_unique<ui::UINode>();

        auto& title = ui.root->add(ui::widgets::LabelWidget{
                                        .text = "SETTINGS",
                                        .align = NK_TEXT_CENTERED
                                    }, {400.f, 40.f});
        title.alignToParent(ui::Alignment::Center, {0.f, -160.f});

        // "CPU" first, then every OpenCL GPU; the choice is saved as collision.backend
        auto& detector = game.getCollisionDetector();
        std::vector<std::string> collisionOptions{
            !systems::OpenCLCollisionDetector::builtWithOpenCL() ? "CPU (built without OpenCL)"
            : detector.getAvailableDeviceNames().empty()           ? "CPU (no GPU found)"
                                                                     : "CPU"};
        for (const auto& device : detector.getAvailableDeviceNames()) collisionOptions.push_back(device);

        auto& gpuLabel = ui.root->add(ui::widgets::LabelWidget{
                                          .text = "COLLISION",
                                          .align = NK_TEXT_LEFT
                                      }, {120.f, 28.f});
        gpuLabel.alignTo(title, ui::Alignment::TopCenter, ui::Alignment::BottomCenter, {-110.f, 28.f});

        auto& gpuDropdown = ui.root->add(ui::widgets::DropdownWidget{
                                            .options = std::move(collisionOptions),
                                            .selected = detector.activeIndex() + 1,
                                            .onSelectionChanged = [this](const int selected) {
                                                auto& collision = this->game.getCollisionDetector();
                                                auto& settings = this->game.getSettings()->collision;
                                                if (selected <= 0) {
                                                    collision.useCpu();
                                                    settings.backend = "cpu";
                                                } else if (collision.selectDevice(static_cast<std::size_t>(selected - 1))) {
                                                    settings.backend = collision.activeName();
                                                }
                                                // a GPU that failed to start leaves the CPU in use; show that
                                                showActiveCollisionBackend();
                                            },
                                            .itemHeight = 24
                                        }, {240.f, 28.f});
        collisionDropdown = &gpuDropdown;
        gpuDropdown.alignTo(gpuLabel, ui::Alignment::CenterLeft, ui::Alignment::CenterRight, {8.f, 0.f});

        auto& volumeLabel = ui.root->add(ui::widgets::LabelWidget{
                                             .text = "VOLUME",
                                             .align = NK_TEXT_LEFT
                                         }, {120.f, 28.f});
        volumeLabel.alignTo(gpuLabel, ui::Alignment::TopLeft, ui::Alignment::BottomLeft, {0.f, 12.f});
        ui.root->add(ui::widgets::SliderWidget{
                         .value = static_cast<float>(game.getSettings()->audio.master_volume),
                         .min = 0.f,
                         .max = 1.f,
                         .step = 0.05f,
                         // saved with the other settings when the game closes
                         .onChanged = [this](const float volume) {
                             this->game.getSettings()->audio.master_volume = volume;
                             this->game.getAudio().setMasterVolume(volume);
                             this->game.getAudio().play("pickup", 1.f, 0.f);
                         }
                     }, {240.f, 28.f})
            .alignTo(volumeLabel, ui::Alignment::CenterLeft, ui::Alignment::CenterRight, {8.f, 0.f});

        ui.root->add(ui::widgets::ButtonWidget{
                         .text = "BACK",
                         .onClick = [this] { this->game.getSceneManager().changeScene("main_menu"); },
                         .style = buttonStyle
                     }, {180.f, 52.f}).alignToParent(ui::Alignment::Center, {0.f, 80.f});
    }

    void SceneSettings::init() {
        showActiveCollisionBackend();
    }

    void SceneSettings::showActiveCollisionBackend() {
        if (!collisionDropdown) return;
        if (auto* dropdown = collisionDropdown->getWidget<ui::widgets::DropdownWidget>()) {
            dropdown->selected = game.getCollisionDetector().activeIndex() + 1;
        }
    }

    void SceneSettings::destroy() {
    }

    void SceneSettings::update(float elapsedTime) {
        world->getECS().update(elapsedTime);
    }
}
