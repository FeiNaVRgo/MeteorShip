#ifndef METEORSHIP_SCENERUNSLOTS_H
#define METEORSHIP_SCENERUNSLOTS_H

#include <array>
#include <optional>
#include <string>

#include "game/SceneLogic/Scenes/SceneBase.h"

namespace ms::scene_logic::scenes {
    // One save file (the one SceneSaveFiles opened): its name, which can be changed, how it
    // has gone so far, and its three run slots. An empty slot starts a NEW RUN (choosing a
    // pilot first); a filled one can CONTINUE from where it was last saved, or be
    // ABANDONED (after a second click to confirm). COLLECTION shows what it has unlocked,
    // RECORD how its runs have gone (SceneRecord).
    class SceneRunSlots : public SceneBase {
        // the save file's name while it is being edited
        std::array<char, 33> nameBuffer{};
        int nameLength = 0;
        // pressed in drawUI, carried out in the next update (never while the UI draws)
        std::optional<int> started;
        std::optional<int> continued;
        std::optional<int> abandoned;
        bool renamed = false;
        bool backPressed = false;
        bool collectionPressed = false;
        bool recordPressed = false;
        // the slot whose ABANDON was clicked once; the second click abandons it
        std::optional<int> confirming;

    public:
        SceneRunSlots(Game& game, std::string name);

        void init() override;
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENERUNSLOTS_H
