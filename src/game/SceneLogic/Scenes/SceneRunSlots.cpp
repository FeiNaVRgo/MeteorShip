#include "game/SceneLogic/Scenes/SceneRunSlots.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <utility>
#include <vector>

#include "game/Game.h"
#include "game/SceneLogic/Saves/Stats.h"
#include "game/SceneLogic/Scenes/SceneSaveFiles.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
    SceneRunSlots::SceneRunSlots(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    void SceneRunSlots::init() {
        started.reset();
        continued.reset();
        abandoned.reset();
        confirming.reset();
        renamed = backPressed = collectionPressed = recordPressed = false;
        auto& profiles = game.getProfiles();
        // nothing chosen on the list: the save file the last run was in, if any
        if (profiles.selected() < 0) profiles.select(game.getRunSetup().profile);
        const auto* profile = profiles.get(profiles.selected());
        const std::string name = profile ? profile->name : std::string();
        nameLength = static_cast<int>(std::min(name.size(), nameBuffer.size() - 1));
        std::memcpy(nameBuffer.data(), name.data(), static_cast<std::size_t>(nameLength));
    }

    void SceneRunSlots::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        auto& profiles = game.getProfiles();
        const int index = profiles.selected();
        auto* profile = profiles.get(index);
        auto& scenes = game.getSceneManager();
        // nothing opened (or it went away): back to the list
        if (!profile || std::exchange(backPressed, false)) {
            scenes.changeScene("save_files");
            return;
        }
        if (std::exchange(collectionPressed, false)) {
            scenes.changeScene("collection");
            return;
        }
        if (std::exchange(recordPressed, false)) {
            scenes.changeScene("record");
            return;
        }
        if (std::exchange(renamed, false)) {
            std::string name(nameBuffer.data(), static_cast<std::size_t>(nameLength));
            if (!name.empty() && name != profile->name) {
                profile->name = std::move(name);
                (void)profiles.save(index);
            }
        }
        if (const auto slot = std::exchange(abandoned, std::nullopt)) {
            // given up: counted, and its slot emptied (which writes the save file)
            if (profile->slots[static_cast<std::size_t>(*slot)]) saves::addCounter(profile->counters, saves::counter::RunsAbandoned);
            profiles.eraseRun(index, *slot);
            confirming.reset();
        }
        auto& setup = game.getRunSetup();
        if (const auto slot = std::exchange(started, std::nullopt)) {
            setup = {.pilot = setup.pilot, .profile = index, .slot = *slot, .resume = false};
            scenes.changeScene("pilot_select");
        } else if (const auto slot = std::exchange(continued, std::nullopt)) {
            const auto& summary = profile->slots[static_cast<std::size_t>(*slot)];
            setup = {.pilot = summary ? summary->pilot : setup.pilot, .profile = index, .slot = *slot, .resume = true};
            scenes.changeScene("main");
        }
    }

    void SceneRunSlots::drawUI(ui::Ui& ui) {
        using Kind = ui::RunSlotsChoice::Kind;
        const auto* profile = game.getProfiles().get(game.getProfiles().selected());
        if (!profile) return;
        std::vector<ui::RunSlotRow> rows;
        for (int slot = 0; slot < saves::SlotCount; ++slot) {
            const auto& summary = profile->slots[static_cast<std::size_t>(slot)];
            ui::RunSlotRow row{.filled = summary.has_value()};
            if (summary) {
                row.pilot = summary->pilotName;
                row.savedAt = summary->savedAt;
                row.wave = summary->wave;
                row.score = summary->score;
                row.time = ui::formatTime(summary->time);
                row.confirming = confirming == slot;
            }
            rows.push_back(std::move(row));
        }
        const auto summary = std::format("Best score {}  ·  best wave {}  ·  {} runs started, {} lost  ·  {} played",
                                         profile->bestScore, profile->bestWave, profile->runsStarted, profile->runsLost,
                                         formatPlayTime(profile->playTime));
        const auto choice = ui.runSlots({.name = {.buffer = nameBuffer.data(),
                                                  .capacity = static_cast<int>(nameBuffer.size()),
                                                  .length = &nameLength},
                                         .summary = summary,
                                         .slots = rows});
        if (!choice) return;
        switch (choice->kind) {
            case Kind::Rename: renamed = true; break;
            case Kind::NewRun: started = choice->slot; break;
            case Kind::Continue: continued = choice->slot; break;
            case Kind::Abandon: confirming = choice->slot; break;
            case Kind::ConfirmAbandon: abandoned = choice->slot; break;
            case Kind::CancelAbandon: confirming.reset(); break;
            case Kind::Collection: collectionPressed = true; break;
            case Kind::Record: recordPressed = true; break;
            case Kind::Back: backPressed = true; break;
        }
    }
}
