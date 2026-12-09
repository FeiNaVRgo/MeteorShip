#ifndef METEORSHIP_SCENERECORD_H
#define METEORSHIP_SCENERECORD_H

#include <optional>
#include <string>
#include <vector>

#include "engine/Graphics/AnimatedSprite.h"
#include "game/SceneLogic/Scenes/SceneBase.h"
#include "game/SceneLogic/Scenes/StatIcons.h"
#include "game/UI/UiViews.h"

namespace ms::scene_logic::scenes {
    // A save file's record (from its run slots), from its counters and run history
    // (saves/Stats.h): its numbers with a mark on the wall for every ship lost, the
    // enemies killed by kind (the ones never killed as unknown shapes), what destroyed the
    // ships, its pilots, and its last runs as bars. Escape or BACK go back to the run slots.
    class SceneRecord : public SceneBase {
        StatIcons icons;
        std::string name;
        std::string fileId;
        std::string created;
        std::vector<ui::StatNumber> numbers;
        std::vector<ui::StatTally> kills;
        std::vector<ui::StatTally> causes;
        std::vector<ui::RecordPilotView> pilots;
        std::vector<std::optional<engine::graphics::AnimatedSprite>> portraits; // the pilots' (their views point in)
        std::vector<ui::RecordRunView> runs;
        int deaths = 0;
        int totalKills = 0;
        int profileIndex = -1; // the save file's place
        float seconds = 0.f; // since it opened
        bool backPressed = false;

    public:
        SceneRecord(Game& game, std::string name);

        // reads the save file again
        void init() override;
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENERECORD_H
