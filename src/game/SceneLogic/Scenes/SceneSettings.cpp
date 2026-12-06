//
// Created by iformat on 10/26/26.
//

#include "game/SceneLogic/Scenes/SceneSettings.h"

#include "game/Game.h"
#include "engine/Graphics/GpuChoice.h"
#include "engine/Systems/Physics/OpenCLCollisionDetector.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace ms::scene_logic::scenes {
    namespace {
        // wide enough for a GPU's full name ("NVIDIA GeForce RTX 3060 Laptop GPU")
        constexpr float ControlWidth = 320.f;

        // the dropdown's line for graphics.gpu: its GPU, else the fastest (the first)
        int drawingIndex(const Game& game, const std::string& setting) {
            const auto& gpus = game.getGpuSetup().gpus;
            const auto* gpu = engine::graphics::resolveGpu(gpus, setting);
            return gpu ? static_cast<int>(gpu - gpus.data()) : 0;
        }
    }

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

        // which GPU draws (graphics.gpu), fastest first and picked unless the player picks
        // another; read when the game starts, so a change shows on the next start
        std::vector<std::string> drawingOptions;
        for (const auto& gpu : game.getGpuSetup().gpus) drawingOptions.push_back(gpu.name);
        // nothing to choose from (not Linux, or the kernel lists none): the one drawing now
        if (drawingOptions.empty()) drawingOptions.push_back(game.getRenderer().substr(0, game.getRenderer().find('/')));
        auto& drawingLabel = ui.root->add(engine::ui::widgets::LabelWidget{
                                              .text = "DRAWING",
                                              .align = NK_TEXT_LEFT
                                          }, {120.f, 28.f});
        drawingLabel.below(title, 28.f, -150.f);
        drawingDropdown = &ui.root->add(engine::ui::widgets::DropdownWidget{
                         .options = std::move(drawingOptions),
                         .selected = drawingIndex(game, game.getSettings()->graphics.gpu),
                         .onSelectionChanged = [this](const int selected) {
                             const auto& gpus = this->game.getGpuSetup().gpus;
                             if (selected < 0 || static_cast<std::size_t>(selected) >= gpus.size()) return;
                             // the fastest is kept as "fastest", so another machine picks its own
                             this->game.getSettings()->graphics.gpu =
                                 selected == 0 ? "fastest" : gpus[static_cast<std::size_t>(selected)].pciAddress;
                             showRenderer();
                         },
                         .itemHeight = 24
                     }, {ControlWidth, 28.f});
        drawingDropdown->rightOf(drawingLabel, 8.f);

        auto& gpuLabel = ui.root->add(engine::ui::widgets::LabelWidget{
                                          .text = "COLLISION",
                                          .align = NK_TEXT_LEFT
                                      }, {120.f, 28.f});
        gpuLabel.belowLeft(drawingLabel, 12.f);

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
                                        }, {ControlWidth, 28.f});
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
                     }, {ControlWidth, 28.f})
            .rightOf(volumeLabel, 8.f);

        rendererNote = &ui.root->add(engine::ui::widgets::LabelWidget{.text = "", .align = NK_TEXT_LEFT},
                                     {120.f + 8.f + ControlWidth, 28.f});
        rendererNote->belowLeft(volumeLabel, 12.f);
        showRenderer();

        ui.root->add(engine::ui::widgets::ButtonWidget{
                         .text = "GRAPHICS",
                         .onClick = goTo("graphics_settings"),
                         .style = buttonStyle
                     }, {180.f, 44.f}).alignToParent(engine::ui::Alignment::Center, {0.f, 64.f});

        ui.root->add(engine::ui::widgets::ButtonWidget{
                         .text = "BACK",
                         .onClick = goTo("main_menu"),
                         .style = buttonStyle
                     }, {180.f, 52.f}).alignToParent(engine::ui::Alignment::Center, {0.f, 130.f});
    }

    void SceneSettings::init() {
        showActiveCollisionBackend();
        // the graphics page's DEFAULTS may have changed it meanwhile
        if (auto* dropdown = drawingDropdown ? drawingDropdown->getWidget<engine::ui::widgets::DropdownWidget>() : nullptr) {
            dropdown->selected = drawingIndex(game, game.getSettings()->graphics.gpu);
        }
        showRenderer();
    }

    void SceneSettings::showRenderer() {
        if (!rendererNote) return;
        auto* note = rendererNote->getWidget<engine::ui::widgets::LabelWidget>();
        if (!note) return;
        // "NVIDIA GeForce RTX 3060 Laptop GPU/PCIe/SSE2": the name is what comes before the bus
        const std::string& renderer = game.getRenderer();
        note->text = "NOW: " + renderer.substr(0, renderer.find('/'));
        // the window is drawn on the GPU picked at start; another one takes a restart
        const auto& setup = game.getGpuSetup();
        const auto* wanted = engine::graphics::resolveGpu(setup.gpus, game.getSettings()->graphics.gpu);
        if (wanted && !setup.chosen.empty() && wanted->pciAddress != setup.chosen) note->text += " (RESTART TO SWITCH)";
    }

    void SceneSettings::showActiveCollisionBackend() {
        if (!collisionDropdown) return;
        if (auto* dropdown = collisionDropdown->getWidget<engine::ui::widgets::DropdownWidget>()) {
            dropdown->selected = game.getCollisionDetector().activeIndex() + 1;
        }
    }
}
