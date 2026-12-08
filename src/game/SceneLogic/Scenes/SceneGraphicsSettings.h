#ifndef METEORSHIP_SCENEGRAPHICSSETTINGS_H
#define METEORSHIP_SCENEGRAPHICSSETTINGS_H

// Settings -> GRAPHICS: bloom, vignette, screen effects, lighting, darkness and normal
// maps. Every change applies at once (Game::applyGraphicsSettings) and is saved to
// settings.json when the game closes.

#include <string>

#include "engine/Utility/SaveState/Settings/SettingsData.h"
#include "game/SceneLogic/Scenes/SceneBase.h"

namespace ms::scene_logic::scenes {
    class SceneGraphicsSettings : public SceneBase {
        using Graphics = engine::utility::SettingsData::Graphics;

        // pressed in drawUI, carried out in the next update (never while the UI draws)
        bool backPressed = false;

        [[nodiscard]] Graphics& graphics() const;

    public:
        SceneGraphicsSettings(Game& game, std::string name);
        void init() override { backPressed = false; }
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENEGRAPHICSSETTINGS_H
