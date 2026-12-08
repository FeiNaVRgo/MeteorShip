//
// Created by iformat on 10/26/26.
//

#include "game/SceneLogic/Scenes/SceneSettings.h"

#include <cstddef>
#include <string>
#include <utility>

#include "engine/Graphics/GpuChoice.h"
#include "engine/Systems/Physics/OpenCLCollisionDetector.h"
#include "game/Game.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
    namespace {
        // the drawing list's line for graphics.gpu: its GPU, else the fastest (the first)
        int drawingIndex(const Game& game, const std::string& setting) {
            const auto& gpus = game.getGpuSetup().gpus;
            const auto* gpu = engine::graphics::resolveGpu(gpus, setting);
            return gpu ? static_cast<int>(gpu - gpus.data()) : 0;
        }
    }

    SceneSettings::SceneSettings(Game& game, std::string name) : SceneBase(game, std::move(name)) {
        auto& detector = game.getCollisionDetector();
        collisionOptions.push_back(!engine::systems::OpenCLCollisionDetector::builtWithOpenCL() ? "CPU (built without OpenCL)"
                                   : detector.getAvailableDeviceNames().empty()               ? "CPU (no GPU found)"
                                                                                                : "CPU");
        for (const auto& device : detector.getAvailableDeviceNames()) collisionOptions.push_back(device);
        // read when the game starts, so a change shows on the next start
        for (const auto& gpu : game.getGpuSetup().gpus) drawingOptions.push_back(gpu.name);
        // nothing to choose from (not Linux, or the kernel lists none): the one drawing now
        if (drawingOptions.empty()) drawingOptions.push_back(game.getRenderer().substr(0, game.getRenderer().find('/')));
    }

    void SceneSettings::init() {
        graphicsPressed = backPressed = false;
        showRenderer();
    }

    void SceneSettings::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        if (std::exchange(graphicsPressed, false)) game.getSceneManager().changeScene("graphics_settings");
        else if (std::exchange(backPressed, false)) game.getSceneManager().changeScene("main_menu");
    }

    void SceneSettings::drawUI(ui::Ui& ui) {
        auto& settings = game.getSettings();
        auto& collision = game.getCollisionDetector();
        const auto choice = ui.settings({.drawingOptions = drawingOptions,
                                         .drawing = drawingIndex(game, settings->graphics.gpu),
                                         .collisionOptions = collisionOptions,
                                         .collision = collision.activeIndex() + 1,
                                         .volume = static_cast<float>(settings->audio.master_volume),
                                         .rendererNote = rendererNote});
        if (choice.drawing) {
            const auto& gpus = game.getGpuSetup().gpus;
            if (*choice.drawing >= 0 && static_cast<std::size_t>(*choice.drawing) < gpus.size()) {
                // the fastest is kept as "fastest", so another machine picks its own
                settings->graphics.gpu = *choice.drawing == 0 ? "fastest" : gpus[static_cast<std::size_t>(*choice.drawing)].pciAddress;
                showRenderer();
            }
        }
        if (choice.collision) {
            // a GPU that failed to start leaves the CPU in use, which the list then shows
            if (*choice.collision <= 0) {
                collision.useCpu();
                settings->collision.backend = "cpu";
            } else if (collision.selectDevice(static_cast<std::size_t>(*choice.collision - 1))) {
                settings->collision.backend = collision.activeName();
            }
        }
        if (choice.volume) {
            // saved with the other settings when the game closes
            settings->audio.master_volume = *choice.volume;
            game.getAudio().setMasterVolume(*choice.volume);
            game.getAudio().play("pickup", 1.f, 0.f);
        }
        if (choice.graphics) graphicsPressed = true;
        if (choice.back) backPressed = true;
    }

    void SceneSettings::showRenderer() {
        // "NVIDIA GeForce RTX 3060 Laptop GPU/PCIe/SSE2": the name is what comes before the bus
        const std::string& renderer = game.getRenderer();
        rendererNote = "Drawing on " + renderer.substr(0, renderer.find('/'));
        // the window is drawn on the GPU picked at start; another one takes a restart
        const auto& setup = game.getGpuSetup();
        const auto* wanted = engine::graphics::resolveGpu(setup.gpus, game.getSettings()->graphics.gpu);
        if (wanted && !setup.chosen.empty() && wanted->pciAddress != setup.chosen) rendererNote += " (restart to switch)";
    }
}
