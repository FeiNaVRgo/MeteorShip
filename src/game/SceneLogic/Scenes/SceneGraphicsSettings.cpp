#include "game/SceneLogic/Scenes/SceneGraphicsSettings.h"

#include <array>
#include <utility>
#include <vector>

#include "game/Game.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
    namespace {
        using Graphics = engine::utility::SettingsData::Graphics;

        // one row of the page: a checkbox for a bool setting, else a slider for a number
        struct Control {
            const char* label;
            bool Graphics::* toggle = nullptr;
            double Graphics::* value = nullptr;
            float min = 0.f, max = 1.f, step = 0.05f;
            int column = 0; // 0 effects, 1 lighting
        };

        const std::array<Control, 8> Controls{{
            {.label = "BLOOM", .toggle = &Graphics::bloom},
            {.label = "GLOW", .value = &Graphics::bloom_intensity, .max = 2.f},
            {.label = "VIGNETTE", .value = &Graphics::vignette, .max = 0.6f},
            {.label = "SCREEN FX", .toggle = &Graphics::screen_effects},
            {.label = "LIGHTS", .toggle = &Graphics::lighting, .column = 1},
            {.label = "AMBIENT", .value = &Graphics::ambient, .min = 0.4f, .max = 1.2f, .column = 1},
            {.label = "NORMALS", .toggle = &Graphics::normal_maps, .column = 1},
            {.label = "SURFACE", .value = &Graphics::normal_strength, .max = 2.f, .column = 1},
        }};
    }

    SceneGraphicsSettings::SceneGraphicsSettings(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    SceneGraphicsSettings::Graphics& SceneGraphicsSettings::graphics() const { return game.getSettings()->graphics; }

    void SceneGraphicsSettings::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        if (std::exchange(backPressed, false)) game.getSceneManager().changeScene("settings");
    }

    void SceneGraphicsSettings::drawUI(ui::Ui& ui) {
        auto& saved = graphics();
        std::vector<ui::GraphicsRow> rows;
        for (const auto& control : Controls) {
            ui::GraphicsRow row{.label = control.label, .toggle = control.toggle != nullptr, .column = control.column};
            if (control.toggle) {
                row.on = saved.*control.toggle;
            } else {
                row.value = static_cast<float>(saved.*control.value);
                row.min = control.min;
                row.max = control.max;
                row.step = control.step;
            }
            rows.push_back(std::move(row));
        }
        const auto choice = ui.graphicsSettings({.rows = rows});
        if (choice.row && *choice.row < Controls.size()) {
            const auto& control = Controls[*choice.row];
            if (control.toggle) saved.*control.toggle = choice.on;
            else saved.*control.value = choice.value;
            game.applyGraphicsSettings();
        }
        if (choice.defaults) {
            saved = Graphics{};
            game.applyGraphicsSettings();
        }
        if (choice.back) backPressed = true;
    }
}
