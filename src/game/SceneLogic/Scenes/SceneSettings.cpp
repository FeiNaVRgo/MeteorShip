//
// Created by iformat on 10/26/26.
//

#include "game/SceneLogic/Scenes/SceneSettings.h"

#include "game/Game.h"
#include "engine/Systems/Physics/OpenCLCollisionDetector.h"

#include <string>
#include <utility>
#include <vector>

namespace ms::scene_logic::scenes {
    SceneSettings::SceneSettings(Game& game, std::string name)
        : SceneBase(game, std::move(name)) {
        const auto buttonStyle = menuButtonSkin();
        ui.root = std::make_unique<engine::ui::UINode>();

        auto& title = ui.root->add(engine::ui::widgets::LabelWidget{
                                        .text = "SETTINGS",
                                        .align = NK_TEXT_CENTERED
                                    }, {400.f, 40.f});
        title.alignToParent(engine::ui::Alignment::Center, {0.f, -160.f});

        // "CPU" first, then every OpenCL GPU; the choice is saved as collision.backend
        auto& detector = game.getCollisionDetector();
        std::vector<std::string> collisionOptions{
            !engine::systems::OpenCLCollisionDetector::builtWithOpenCL() ? "CPU (built without OpenCL)"
            : detector.getAvailableDeviceNames().empty()           ? "CPU (no GPU found)"
                                                                     : "CPU"};
        for (const auto& device : detector.getAvailableDeviceNames()) collisionOptions.push_back(device);

        auto& gpuLabel = ui.root->add(engine::ui::widgets::LabelWidget{
                                          .text = "COLLISION",
                                          .align = NK_TEXT_LEFT
                                      }, {120.f, 28.f});
        gpuLabel.below(title, 28.f, -110.f);

        auto& gpuDropdown = ui.root->add(engine::ui::widgets::DropdownWidget{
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
        gpuDropdown.rightOf(gpuLabel, 8.f);

        auto& volumeLabel = ui.root->add(engine::ui::widgets::LabelWidget{
                                             .text = "VOLUME",
                                             .align = NK_TEXT_LEFT
                                         }, {120.f, 28.f});
        volumeLabel.belowLeft(gpuLabel, 12.f);
        ui.root->add(engine::ui::widgets::SliderWidget{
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
            .rightOf(volumeLabel, 8.f);

        ui.root->add(engine::ui::widgets::ButtonWidget{
                         .text = "GRAPHICS",
                         .onClick = goTo("graphics_settings"),
                         .style = buttonStyle
                     }, {180.f, 44.f}).alignToParent(engine::ui::Alignment::Center, {0.f, 14.f});

        ui.root->add(engine::ui::widgets::ButtonWidget{
                         .text = "BACK",
                         .onClick = goTo("main_menu"),
                         .style = buttonStyle
                     }, {180.f, 52.f}).alignToParent(engine::ui::Alignment::Center, {0.f, 80.f});
    }

    void SceneSettings::init() {
        showActiveCollisionBackend();
    }

    void SceneSettings::showActiveCollisionBackend() {
        if (!collisionDropdown) return;
        if (auto* dropdown = collisionDropdown->getWidget<engine::ui::widgets::DropdownWidget>()) {
            dropdown->selected = game.getCollisionDetector().activeIndex() + 1;
        }
    }
}
