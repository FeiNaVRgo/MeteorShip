// Stats: a save file's counters and run history (saves/Stats.h), kept on disk with the
// run's own counters; Steam achievement rules run against a save file; Steam doing
// nothing when it isn't there.

#include "TestFramework.h"

#include <algorithm>
#include <filesystem>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Platform/Steam.h"
#include "engine/Saves/Parts.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Files/DataPath.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/Stats.h"
#include "game/Saves/Unlocks.h"
#include "game/Saves/AchievementRegistry.h"
#include "game/Saves/Achievements.h"
#include "game/Saves/UnlockRules.h"

using namespace ms;
using namespace saves;

namespace {
    struct TempFolder {
        std::filesystem::path path;
        TempFolder() {
            std::random_device device;
            path = std::filesystem::temp_directory_path() / ("meteorship-stats-test-" + std::to_string(device()));
            std::filesystem::create_directories(path);
        }
        ~TempFolder() {
            std::error_code ignore;
            std::filesystem::remove_all(path, ignore);
        }
        TempFolder(const TempFolder&) = delete;
        TempFolder& operator=(const TempFolder&) = delete;
    };

    // what the shipped rules use of a SaveFile (the game binds all of it in lua_save_bindings.cpp)
    void bindSaveFile(sol::state_view lua) {
        saves::installAchievementRegistry(lua);
        lua.new_usertype<saves::SaveFileRef>("SaveFile", sol::no_constructor,
            "best_wave", sol::readonly_property([](const saves::SaveFileRef& save) { return save.get().bestWave; }),
            "best_score", sol::readonly_property([](const saves::SaveFileRef& save) { return save.get().bestScore; }),
            "counter", [](const saves::SaveFileRef& save, const std::string& name) {
                return counterValue(save.get().counters, name);
            },
            "has_unlocked", [](const saves::SaveFileRef& save, const std::string& kind, const std::string& id) {
                return hasUnlocked(save.get(), kind, id);
            });
    }
}

TEST(counters_add_up_by_name_and_list_by_kind) {
    Counters counters;
    CHECK(counterKey(counter::Kills, "scout") == "kills.scout");
    CHECK(counterKey(counter::Kills, "") == "kills");
    addCounter(counters, "kills.scout", 3);
    addCounter(counters, "kills.gunship");
    addCounter(counters, "kills", 4);
    addCounter(counters, "kills.scout", 0);   // nothing
    addCounter(counters, "kills.scout", -5);  // nothing
    addCounter(counters, "killsx.other", 9);  // another name that only starts the same
    CHECK(counterValue(counters, "kills.scout") == 3);
    CHECK(counterValue(counters, "nothing.yet") == 0);

    const auto kills = countsOf(counters, counter::Kills);
    CHECK(kills.size() == 2);
    CHECK(kills[0].first == "scout" && kills[0].second == 3);
    CHECK(kills[1].first == "gunship" && kills[1].second == 1);

    raiseCounter(counters, "best_kills", 10);
    raiseCounter(counters, "best_kills", 4);
    CHECK(counterValue(counters, "best_kills") == 10);

    // a counter stops at the largest int
    counters["distance"] = std::numeric_limits<int>::max() - 1;
    addCounter(counters, "distance", 100);
    CHECK(counterValue(counters, "distance") == std::numeric_limits<int>::max());
}

TEST(a_lost_run_goes_into_the_records_and_the_history) {
    ProfileData profile;
    recordRunLost(profile, {.pilot = "vex", .pilotName = "Vex", .wave = 7, .score = 900, .kills = 40, .time = 312.7f,
                            .scrap = 120, .lostTo = "gunship", .endedAt = "2026-12-09 21:40"});
    recordRunLost(profile, {.pilot = "vex", .pilotName = "Vex", .wave = 3, .score = 200, .kills = 55, .time = 90.f});
    CHECK(profile.runsLost == 2);
    CHECK(profile.bestScore == 900 && profile.bestWave == 7);
    CHECK(counterValue(profile.counters, "deaths") == 2);
    CHECK(counterValue(profile.counters, "deaths.vex") == 2);
    CHECK(counterValue(profile.counters, "killed_by.gunship") == 1);
    CHECK(counterValue(profile.counters, "killed_by.unknown") == 1); // nothing named: unknown
    CHECK(counterValue(profile.counters, "best_wave.vex") == 7);
    CHECK(counterValue(profile.counters, "best_score.vex") == 900);
    CHECK(counterValue(profile.counters, "best_kills") == 55);
    CHECK(counterValue(profile.counters, "longest_run") == 312);
    CHECK(profile.history.size() == 2);
    CHECK(profile.history[0].lostTo == "gunship" && profile.history[1].lostTo == "unknown");
    CHECK(!profile.history[1].endedAt.empty());

    // only the last ones are kept, oldest first
    for (int run = 0; run < static_cast<int>(HistoryLength) + 5; ++run) recordRunLost(profile, {.pilot = "rook", .wave = run});
    CHECK(profile.history.size() == HistoryLength);
    CHECK(profile.history.back().wave == static_cast<int>(HistoryLength) + 4);
    CHECK(profile.history.front().wave == 5);
}

TEST(counters_and_history_are_saved_with_the_save_file_and_the_run) {
    const TempFolder folder;
    {
        Profiles profiles(folder.path / "saves", folder.path / "backups");
        auto& profile = profiles.create(1, "Stats");
        addCounter(profile.counters, "kills.scout", 12);
        recordRunLost(profile, {.pilot = "rook", .pilotName = "Rook", .wave = 4, .lostTo = "black_hole"});
        CHECK(profiles.save(1));
        // the run's counters are one of its parts (SceneMain::listRunParts)
        Counters counters;
        addCounter(counters, "scrap_collected", 33);
        engine::saves::Parts parts;
        parts.add("counters", counters);
        RunSave run;
        run.pilot = "rook";
        run.parts = parts.save();
        CHECK(profiles.saveRun(1, 0, run));
    }
    Profiles again(folder.path / "saves", folder.path / "backups");
    again.load();
    const auto* profile = again.get(1);
    CHECK(profile != nullptr);
    if (!profile) return;
    CHECK(counterValue(profile->counters, "kills.scout") == 12);
    CHECK(profile->history.size() == 1 && profile->history[0].lostTo == "black_hole" && profile->history[0].pilotName == "Rook");
    const auto run = again.loadRun(1, 0);
    Counters counters;
    engine::saves::Parts parts;
    parts.add("counters", counters);
    if (run) parts.load(run->parts);
    CHECK(run && counterValue(counters, "scrap_collected") == 33);
}

TEST(achievement_rules_say_what_a_save_file_has_earned) {
    const TempFolder folder;
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    auto& profile = profiles.create(0);
    sol::state lua;
    lua.open_libraries(sol::lib::base, sol::lib::string);
    bindSaveFile(lua);
    CHECK(lua.safe_script(R"lua(
        achievements.define("FIRST", function(save) return save:counter("kills") >= 1 end)
        achievements.define("WAVE_5", function(save) return save.best_wave >= 5 end)
        achievements.define("BROKEN", function(save) error("on purpose") end)
    )lua", sol::script_pass_on_error).valid());
    CHECK(!lua.safe_script("achievements.define('', function() end)", sol::script_pass_on_error).valid());
    CHECK(!lua.safe_script("achievements.define('X', 5)", sol::script_pass_on_error).valid());

    const auto none = [](std::string_view) { return false; };
    CHECK(saves::earnedAchievements(lua, profiles, 0, none).empty()); // the broken rule is logged
    profile.counters["kills"] = 1;
    profile.bestWave = 6;
    auto earned = saves::earnedAchievements(lua, profiles, 0, none);
    std::ranges::sort(earned);
    CHECK((earned == std::vector<std::string>{"FIRST", "WAVE_5"}));
    // what Steam already has isn't asked again
    earned = saves::earnedAchievements(lua, profiles, 0, [](const std::string_view name) { return name == "FIRST"; });
    CHECK((earned == std::vector<std::string>{"WAVE_5"}));
    CHECK(saves::earnedAchievements(lua, profiles, 3, none).empty()); // no save file there

    // without Steam no rule runs at all
    engine::platform::Steam steam;
    CHECK(!steam.start({.enabled = false}));
    CHECK(saves::checkAchievements(lua, profiles, 0, steam) == 0);
}

TEST(the_shipped_achievement_rules_run) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    bindSaveFile(scripts.state());
    engine::assets::AssetManager assets;
    const content::DefinitionLoader loader{scripts, assets};
    loader.loadAchievements();
    const sol::table rules = scripts.state()["achievements"]["rules"];
    std::size_t defined = 0;
    for (const auto& entry : rules) {
        (void)entry;
        ++defined;
    }
    CHECK(defined > 0);

    const TempFolder folder;
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    auto& profile = profiles.create(0);
    // an empty save file has earned nothing, and every rule runs without an error
    CHECK(saves::earnedAchievements(scripts.state(), profiles, 0, {}).empty());
    profile.bestWave = 99;
    profile.counters = {{"kills", 5000}, {"kills.gunship", 99}, {"kills.dreadnought", 1}, {"longest_run", 4000},
                        {"scrap_collected", 5000}, {"destroyed.asteroid", 500}, {"deaths", 50}, {"killed_by.black_hole", 1}};
    (void)unlock(profile, "pilot", "vex");
    (void)unlock(profile, "pilot", "bastion");
    // a save file that has done everything has earned every one
    CHECK(saves::earnedAchievements(scripts.state(), profiles, 0, {}).size() == defined);
}

TEST(steam_does_nothing_when_it_isnt_there) {
    engine::platform::Steam steam;
    CHECK(!steam.available());
    CHECK(!steam.start({.enabled = false}));
    CHECK(!steam.available());
    CHECK(!steam.unlockAchievement("FIRST_BLOOD"));
    CHECK(!steam.hasAchievement("FIRST_BLOOD"));
    CHECK(!steam.setStat("kills", 3));
    CHECK(!steam.getStat("kills"));
    CHECK(!steam.setPresence("status", "Wave 3"));
    CHECK(!steam.overlayOpen());
    steam.update(0.016f);
    steam.storeStats();
    steam.clearPresence();
    // no library in an empty folder (unless one is on the library path, which then has no
    // Steam running for a test): still nothing breaks
    const TempFolder folder;
    (void)steam.start({.appId = 0, .folder = folder.path});
    steam.update(0.016f);
    steam.shutdown();
    CHECK(!steam.available());
    CHECK(!engine::platform::Steam::restartThroughSteam({.appId = 0, .folder = folder.path}));
}
