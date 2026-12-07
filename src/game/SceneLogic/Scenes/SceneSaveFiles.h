#ifndef METEORSHIP_SCENESAVEFILES_H
#define METEORSHIP_SCENESAVEFILES_H

#include <optional>
#include <string>

#include "game/SceneLogic/Scenes/SceneBase.h"

namespace ms::scene_logic::scenes {
    // PLAY: the five save files (saves::Profiles). OPEN goes to a save file's run slots,
    // NEW makes one in an empty place, DELETE (after a second click to confirm) moves one
    // into the backups folder.
    class SceneSaveFiles : public SceneBase {
        // pressed in drawUI, carried out in the next update (never while Nuklear draws)
        std::optional<int> opened;
        std::optional<int> created;
        std::optional<int> erased;
        bool backPressed = false;
        // the save file whose DELETE was clicked once; the second click deletes it
        std::optional<int> confirming;

    public:
        SceneSaveFiles(Game& game, std::string name);

        // reads the save files again
        void init() override;
        void update(float elapsedTime) override;
        void drawUI(nk_context* ctx) override;
    };

    // "1h 05m" or "12m"
    [[nodiscard]] std::string formatPlayTime(float seconds);
}

#endif //METEORSHIP_SCENESAVEFILES_H
