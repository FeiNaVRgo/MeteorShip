#include "game/SceneLogic/Scenes/SceneRecord.h"

#include <algorithm>
#include <format>
#include <map>
#include <utility>

#include "game/Game.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Saves/Stats.h"
#include "game/SceneLogic/Saves/Unlocks.h"
#include "game/SceneLogic/Scenes/ScenePilotSelect.h"
#include "game/Scripting/Pilots.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
    SceneRecord::SceneRecord(Game& game, std::string name) : SceneBase(game, std::move(name)), icons(game) {}

    void SceneRecord::init() {
        namespace counter = saves::counter;
        using Format = ui::StatNumber::Format;
        backPressed = false;
        seconds = 0.f;
        numbers.clear();
        kills.clear();
        causes.clear();
        pilots.clear();
        portraits.clear();
        runs.clear();
        icons.clear();

        auto& profiles = game.getProfiles();
        const int index = profiles.selected() >= 0 ? profiles.selected() : game.getRunSetup().profile;
        profileIndex = index;
        const auto* profile = profiles.get(index);
        if (!profile) return;
        const auto& counters = profile->counters;
        const auto value = [&](const std::string_view key) { return static_cast<double>(saves::counterValue(counters, key)); };
        name = profile->name;
        fileId = std::format("save {} {}", index + 1, profile->created);
        created = profile->created;
        deaths = std::max(profile->runsLost, saves::counterValue(counters, counter::Deaths));

        // bodies broken up, all kinds together; "rocks" when that is all they were
        int broken = 0;
        bool onlyRocks = true;
        for (const auto& [kind, count] : saves::countsOf(counters, counter::Destroyed)) {
            broken += count;
            onlyRocks = onlyRocks && icons.tally(kind, count).icon.shape == ui::StatIcon::Shape::Rock;
        }

        // the most telling first: a small window shows only the top of the list
        numbers = {
            {.name = "TIME IN SERVICE", .value = profile->playTime, .format = Format::Time},
            {.name = "RUNS STARTED", .value = static_cast<double>(profile->runsStarted)},
            {.name = "WAVES CLEARED", .value = value(counter::WavesCleared)},
            {.name = "BEST WAVE", .value = static_cast<double>(profile->bestWave)},
            {.name = "BEST SCORE", .value = static_cast<double>(profile->bestScore)},
            {.name = "MOST KILLS IN A RUN", .value = value(counter::BestKills)},
            {.name = "LONGEST RUN", .value = value(counter::LongestRun), .format = Format::Time},
            {.name = "SCRAP RECOVERED", .value = value(counter::ScrapCollected)},
            {.name = "SCRAP SPENT", .value = value(counter::ScrapSpent)},
            {.name = "DAMAGE DEALT", .value = value(counter::DamageDealt)},
            {.name = "DAMAGE TAKEN", .value = value(counter::DamageTaken)},
            {.name = "DISTANCE FLOWN", .value = value(counter::Distance), .format = Format::Distance},
            {.name = onlyRocks ? "ROCKS BROKEN" : "BODIES BROKEN", .value = static_cast<double>(broken)},
            {.name = "ITEMS BOUGHT", .value = value(counter::ItemsBought)},
            {.name = "ITEMS RECOVERED", .value = value(counter::ItemsPickedUp)},
            {.name = "RUNS ABANDONED", .value = value(counter::RunsAbandoned)},
        };

        // every enemy kind, killed or not; kinds no longer in the game but killed once too
        std::map<std::string, int, std::less<>> killed;
        for (const auto& [id, count] : saves::countsOf(counters, counter::Kills)) killed[id] = count;
        for (const auto& enemy : game.getCatalog().getEnemies()) {
            const auto found = killed.find(enemy.id);
            kills.push_back(icons.tally(enemy.id, found == killed.end() ? 0 : found->second));
            if (found != killed.end()) killed.erase(found);
        }
        for (const auto& [id, count] : killed) kills.push_back(icons.tally(id, count));
        // the most killed first, the unknown ones last in the catalog's order
        std::ranges::stable_sort(kills, [](const ui::StatTally& a, const ui::StatTally& b) { return a.count > b.count; });
        totalKills = saves::counterValue(counters, counter::Kills);

        for (const auto& [cause, count] : saves::countsOf(counters, counter::KilledBy)) causes.push_back(icons.tally(cause, count));

        const auto everyPilot = scripting::listPilots(game.getScripts().state());
        portraits.reserve(everyPilot.size());
        for (const auto& pilot : everyPilot) {
            auto look = pilotLook(game.getAssetManager(), pilot);
            portraits.push_back(std::move(look.image));
            pilots.push_back({
                .name = pilot.name,
                .portrait = nullptr, // pointed at once every portrait is in place
                .tint = look.tint,
                .locked = !saves::isAvailable(profile, saves::PilotKind, pilot.id, pilot.locked),
                .runs = saves::counterValue(counters, saves::counterKey(counter::Runs, pilot.id)),
                .deaths = saves::counterValue(counters, saves::counterKey(counter::Deaths, pilot.id)),
                .bestWave = saves::counterValue(counters, saves::counterKey(counter::BestWave, pilot.id)),
                .time = static_cast<float>(saves::counterValue(counters, saves::counterKey(counter::Time, pilot.id))),
            });
        }
        for (std::size_t i = 0; i < pilots.size(); ++i) {
            if (portraits[i]) pilots[i].portrait = &portraits[i]->sprite;
        }

        for (const auto& run : profile->history) {
            runs.push_back({.pilotName = run.pilotName.empty() ? run.pilot : run.pilotName,
                            .wave = run.wave,
                            .score = run.score,
                            .kills = run.kills,
                            .time = run.time,
                            .lostTo = icons.tally(run.lostTo, 1).name,
                            .endedAt = run.endedAt});
        }
    }

    void SceneRecord::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        seconds += elapsedTime;
        // nothing to show (the save file went away), or BACK
        if (!game.getProfiles().get(profileIndex) || std::exchange(backPressed, false)) {
            game.getSceneManager().changeScene("run_slots");
        }
    }

    void SceneRecord::drawUI(ui::Ui& ui) {
        const auto choice = ui.record({.seconds = seconds,
                                       .name = name,
                                       .fileId = fileId,
                                       .created = created,
                                       .numbers = numbers,
                                       .deaths = deaths,
                                       .kills = kills,
                                       .totalKills = totalKills,
                                       .causes = causes,
                                       .pilots = pilots,
                                       .runs = runs});
        if (choice == ui::RecordChoice::Back) backPressed = true;
    }
}
