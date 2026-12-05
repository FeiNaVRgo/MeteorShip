#ifndef METEORSHIP_SCENEGRAPHICSSETTINGS_H
#define METEORSHIP_SCENEGRAPHICSSETTINGS_H

// Settings -> GRAPHICS: bloom, vignette, screen effects, lighting, darkness and normal
// maps. Every change applies at once (Game::applyGraphicsSettings) and is saved to
// settings.json when the game closes.

#include <functional>
#include <string>
#include <vector>

#include "game/SceneLogic/Scenes/SceneBase.h"
#include "engine/Utility/SaveState/Settings/SettingsData.h"

namespace ms::scene_logic::scenes {
    class SceneGraphicsSettings : public SceneBase {
        using Graphics = engine::utility::SettingsData::Graphics;

        // put each control back to the saved value (on entering, and after DEFAULTS)
        std::vector<std::function<void()>> refreshers;

        [[nodiscard]] Graphics& graphics() const;
        // a labelled row under `above`; returns the label, for the next row to go under
        engine::ui::UINode& addCheckbox(const engine::ui::UINode& above, const std::string& text, bool Graphics::* field);
        engine::ui::UINode& addSlider(const engine::ui::UINode& above, const std::string& text, double Graphics::* field, float min,
                              float max, float step);
        void refresh();

    public:
        SceneGraphicsSettings(Game& game, std::string name);

        void init() override;
    };
}

#endif //METEORSHIP_SCENEGRAPHICSSETTINGS_H
