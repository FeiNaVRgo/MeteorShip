#include "game/SceneLogic/Scenes/SceneSaveFiles.h"

#include <format>
#include <utility>
#include <vector>

#include "game/Game.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
    std::string formatPlayTime(const float seconds) {
        const int minutes = static_cast<int>(seconds / 60.f);
        return minutes >= 60 ? std::format("{}h {:02}m", minutes / 60, minutes % 60) : std::format("{}m", minutes);
    }

    SceneSaveFiles::SceneSaveFiles(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    void SceneSaveFiles::init() {
        opened.reset();
        created.reset();
        erased.reset();
        confirming.reset();
        backPressed = false;
        game.getProfiles().load();
    }

    void SceneSaveFiles::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        auto& profiles = game.getProfiles();
        if (const auto index = std::exchange(erased, std::nullopt)) profiles.erase(*index);
        if (const auto index = std::exchange(created, std::nullopt)) {
            profiles.create(*index);
            opened = index;
        }
        if (const auto index = std::exchange(opened, std::nullopt)) {
            profiles.select(*index);
            game.getSceneManager().changeScene("run_slots");
        } else if (std::exchange(backPressed, false)) {
            game.getSceneManager().changeScene("main_menu");
        }
    }

    void SceneSaveFiles::drawUI(ui::Ui& ui) {
        using Kind = ui::SaveFilesChoice::Kind;
        const auto& profiles = game.getProfiles();
        std::vector<ui::SaveFileRow> rows;
        for (int index = 0; index < saves::ProfileCount; ++index) {
            const auto& profile = profiles.at(index);
            ui::SaveFileRow row{.exists = static_cast<bool>(profile)};
            if (profile) {
                row.name = profile->name;
                for (const auto& slot : profile->slots) row.runs += slot ? 1 : 0;
                row.bestScore = profile->bestScore;
                row.playTime = formatPlayTime(profile->playTime);
                row.confirming = confirming == index;
            }
            rows.push_back(std::move(row));
        }
        const auto choice = ui.saveFiles({.rows = rows, .slotCount = saves::SlotCount});
        if (!choice) return;
        switch (choice->kind) {
            case Kind::Open: opened = choice->index; break;
            case Kind::New: created = choice->index; break;
            case Kind::Delete: confirming = choice->index; break;
            case Kind::ConfirmDelete: erased = choice->index; break;
            case Kind::CancelDelete: confirming.reset(); break;
            case Kind::Back: backPressed = true; break;
        }
    }
}
