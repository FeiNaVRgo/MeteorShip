#include "game/Run/RunSaveFile.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <sol/sol.hpp>

#include "engine/Core/Log.h"
#include "game/Content/Catalog.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Item.h"
#include "game/Pilots/Pilots.h"
#include "game/Saves/Achievements.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/Stats.h"
#include "game/Saves/UnlockRules.h"
#include "game/Saves/Unlocks.h"

namespace ms::run {
    namespace counter = saves::counter;

    void RunSaveFile::choose(const RunSetup& setup) {
        const bool there = profiles.get(setup.profile) && setup.slot >= 0 && setup.slot < saves::SlotCount;
        run.profile = there ? setup.profile : -1;
        run.slot = there ? setup.slot : -1;
    }

    saves::ProfileData* RunSaveFile::data() const { return run.profile >= 0 ? profiles.get(run.profile) : nullptr; }

    std::optional<saves::RunSave> RunSaveFile::loadRun() const {
        if (run.profile < 0) return std::nullopt;
        auto saved = profiles.loadRun(run.profile, run.slot);
        if (!saved) engine::log::warn("No saved run in slot {}; starting a new one", run.slot + 1);
        return saved;
    }

    void RunSaveFile::saveRun(const saves::RunSave& saved) {
        if (!data()) return;
        countPlayTime();
        if (profiles.saveRun(run.profile, run.slot, saved)) {
            engine::log::info("Run saved in slot {} (wave {}, {} chunks)", run.slot + 1, saved.summary.wave, saved.chunks.size());
        }
    }

    void RunSaveFile::eraseRun() {
        if (!data()) return;
        profiles.eraseRun(run.profile, run.slot);
        run.profile = run.slot = -1;
    }

    void RunSaveFile::leave() {
        if (!data()) return;
        countPlayTime();
        (void)profiles.save(run.profile);
    }

    void RunSaveFile::count(const std::string_view key, const int amount) { run.counts.add(data(), key, amount); }

    void RunSaveFile::countPlayTime() {
        auto* saveFile = data();
        if (!saveFile) return;
        saveFile->playTime += std::max(0.f, run.stats.timeSurvived - run.timeCounted);
        // the pilot's flying time in whole seconds: those crossed since the last call
        const auto whole = [](const float seconds) { return static_cast<int>(std::floor(std::max(0.f, seconds))); };
        saves::addCounter(saveFile->counters, saves::counterKey(counter::Time, run.pilotId),
                          whole(run.stats.timeSurvived) - whole(run.timeCounted));
        run.timeCounted = run.stats.timeSurvived;
    }

    void RunSaveFile::recordStart() {
        if (auto* saveFile = data()) ++saveFile->runsStarted;
        count(saves::counterKey(counter::Runs, run.pilotId));
    }

    void RunSaveFile::recordWaveCleared(const int wave) {
        count(counter::WavesCleared);
        count(saves::counterKey(counter::WavesCleared, run.pilotId));
        if (auto* saveFile = data()) saveFile->bestWave = std::max(saveFile->bestWave, wave);
        checkUnlocks();
    }

    void RunSaveFile::recordLost(const int wave) {
        auto* saveFile = data();
        if (!saveFile) return;
        countPlayTime();
        saves::recordRunLost(*saveFile, {.pilot = run.pilotId,
                                         .pilotName = pilotName(),
                                         .wave = wave,
                                         .score = run.stats.score,
                                         .kills = run.stats.kills,
                                         .time = run.stats.timeSurvived,
                                         .scrap = saves::counterValue(run.counts.getCounters(), counter::ScrapCollected),
                                         .lostTo = run.counts.lostTo(),
                                         .endedAt = saves::nowText()});
        // a rule may wait for a lost run (or the records it set)
        checkUnlocks();
    }

    std::string RunSaveFile::pilotName() const {
        const auto pilot = pilots::readPilot(lua, run.pilotId);
        return pilot ? pilot->name : run.pilotId;
    }

    bool RunSaveFile::isAvailable(const inventory::ItemKind kind, const std::string_view id) const {
        return saves::isAvailable(data(), inventory::nameOf(kind), id, catalog.lockedHint(kind, id));
    }

    void RunSaveFile::markFound(const std::string_view kind, const std::string_view id) {
        if (auto* saveFile = data(); saveFile && !id.empty()) (void)saves::markFound(*saveFile, kind, id);
    }

    void RunSaveFile::markPilotFound() { markFound(saves::PilotKind, run.pilotId); }

    void RunSaveFile::markFound(const inventory::Spell& spell) {
        markFound(inventory::nameOf(inventory::ItemKind::Spell), spell.getId());
    }

    void RunSaveFile::markFound(const inventory::Turret& turret) {
        markFound(inventory::nameOf(inventory::ItemKind::Turret), turret.getId());
        for (const auto& spell : turret.getSpells()) {
            if (spell) markFound(*spell);
        }
    }

    void RunSaveFile::markFound(const inventory::Item& item) {
        item.visit([this](const auto& held) { markFound(held); });
    }

    void RunSaveFile::markFound(const inventory::Inventory& inventory) {
        const auto held = inventory.saveLoadout();
        for (const auto& spell : held.spells) {
            if (spell) markFound(*spell);
        }
        for (const auto& turret : held.turrets) {
            if (turret) markFound(*turret);
        }
    }

    void RunSaveFile::checkUnlocks() {
        if (run.profile < 0) return;
        (void)saves::checkUnlocks(lua, profiles, run.profile);
        // Steam's achievements go by the same save file (nothing runs without Steam)
        (void)saves::checkAchievements(lua, profiles, run.profile, steam);
    }

    std::vector<RunSaveFile::News> RunSaveFile::takeNews() {
        std::vector<News> news;
        for (auto& [index, kind, id] : profiles.takeNews()) {
            if (index != run.profile) continue; // another save file's (the menus')
            std::string name = id;
            if (const auto itemKind = inventory::itemKindNamed(kind)) {
                if (const auto* item = catalog.find(*itemKind, id)) name = item->getName();
            } else if (const auto pilot = pilots::readPilot(lua, id)) {
                name = pilot->name;
            }
            news.push_back({.kind = std::move(kind), .id = std::move(id), .name = std::move(name)});
        }
        return news;
    }
}
