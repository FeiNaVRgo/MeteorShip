#include "TestFramework.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "game/Run/Waves.h"

using namespace ms;

namespace {
    std::filesystem::path writeTempFile(const std::string& name, const std::string& contents) {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream(path) << contents;
        return path;
    }

    run::WavePlan twoWavePlan() {
        run::WavePlan plan;
        plan.loopHealthScale = 2.f;
        plan.loopCountScale = 2.f;
        plan.waves.push_back({.entries = {{.enemy = "scout", .count = 3, .delay = 0.f, .interval = 1.f,
                                           .spawn = run::SpawnPattern::Ring}},
                              .pause = 1.f});
        plan.waves.push_back({.entries = {{.enemy = "scout", .count = 4, .delay = 0.f, .interval = 0.f,
                                           .spawn = run::SpawnPattern::Formation}},
                              .pause = 1.f});
        return plan;
    }

    // advances the director in 0.1 s steps; returns how many spawns it asked for
    int advance(run::WaveDirector& director, const float seconds, const std::size_t enemiesAlive,
                std::vector<run::SpawnRequest>* last = nullptr) {
        int spawned = 0;
        for (int step = 0; step < static_cast<int>(seconds * 10.f + 0.5f); ++step) {
            std::vector<run::SpawnRequest> spawns;
            director.update(0.1f, enemiesAlive, spawns);
            spawned += static_cast<int>(spawns.size());
            if (last && !spawns.empty()) *last = spawns;
        }
        return spawned;
    }
}

TEST(wave_file_is_read) {
    const auto path = writeTempFile("meteorship_waves_ok.json", R"({
        "loop_health_scale": 1.5,
        "waves": [ { "pause": 2, "entries": [
            { "enemy": "scout", "count": 4, "delay": 1, "interval": 0.5, "spawn": "edge" } ] } ]
    })");
    const auto plan = run::loadWavePlan(path);
    CHECK(plan.waves.size() == 1);
    CHECK(plan.loopHealthScale == 1.5f);
    CHECK(plan.waves[0].pause == 2.f);
    CHECK(plan.waves[0].entries[0].count == 4);
    CHECK(plan.waves[0].entries[0].spawn == run::SpawnPattern::Edge);
}

TEST(bad_wave_files_throw) {
    CHECK_THROWS(run::loadWavePlan(std::filesystem::temp_directory_path() / "meteorship_no_such_file.json"));
    const auto badPattern = writeTempFile("meteorship_waves_bad.json", R"({
        "waves": [ { "entries": [ { "enemy": "scout", "spawn": "spiral" } ] } ] })");
    CHECK_THROWS(run::loadWavePlan(badPattern));
}

TEST(wave_waits_for_its_pause_then_spawns_on_schedule) {
    run::WaveDirector director;
    director.reset(twoWavePlan());
    CHECK(director.betweenWaves());
    CHECK(advance(director, 0.5f, 0) == 0);   // still in the 1 s pause
    CHECK(advance(director, 0.6f, 0) == 1);   // wave 1 starts, first scout at once
    CHECK(director.waveNumber() == 1);
    CHECK(advance(director, 2.f, 1) == 2);    // the other two, one per second
    CHECK(advance(director, 3.f, 1) == 0);    // all spawned, but one is still alive
    CHECK(!director.betweenWaves());
}

TEST(next_wave_starts_once_everything_is_dead) {
    run::WaveDirector director;
    director.reset(twoWavePlan());
    advance(director, 4.f, 1);                // wave 1 fully spawned, enemies alive
    advance(director, 0.1f, 0);               // all dead: pause before wave 2
    CHECK(director.betweenWaves());
    std::vector<run::SpawnRequest> last;
    CHECK(advance(director, 1.5f, 1, &last) == 4); // the formation arrives in one go
    CHECK(director.waveNumber() == 2);
    CHECK(last.size() == 4);
    CHECK(last.back().pattern == run::SpawnPattern::Formation);
}

TEST(waves_loop_harder) {
    run::WaveDirector director;
    director.reset(twoWavePlan());
    advance(director, 4.f, 1);
    advance(director, 0.1f, 0);
    advance(director, 1.5f, 1);
    advance(director, 0.1f, 0);               // wave 2 cleared: back to wave 1, round 2
    std::vector<run::SpawnRequest> last;
    const int spawned = advance(director, 10.f, 1, &last);
    CHECK(spawned == 6);                  // 3 scouts x count scale 2
    CHECK(last.back().healthScale == 2.f);
    CHECK(director.waveNumber() == 3);
}

TEST(wave_spawn_can_name_a_lua_function) {
    const auto plan = run::loadWavePlan(writeTempFile("meteorship_waves_lua.json", R"({
        "script": "scripts/lua/waves.lua",
        "waves": [{ "entries": [
            { "enemy": "scout", "count": 2, "spawn": "spiral" },
            { "enemy": "scout", "count": 1, "spawn": "edge" }
        ] }]
    })"));
    CHECK(plan.script == "scripts/lua/waves.lua");
    CHECK(plan.waves[0].entries[0].spawnFunction == "spiral");
    CHECK(plan.waves[0].entries[1].spawnFunction.empty());
    CHECK(plan.waves[0].entries[1].spawn == run::SpawnPattern::Edge);

    // the function's name reaches the spawn requests, for the scene to call
    run::WaveDirector director;
    director.reset(plan);
    std::vector<run::SpawnRequest> all;
    for (int step = 0; step < 60; ++step) director.update(0.1f, 0, all); // past the 3 s pause
    CHECK(director.script() == "scripts/lua/waves.lua");
    CHECK(std::ranges::count_if(all, [](const run::SpawnRequest& r) { return r.spawnFunction == "spiral"; }) == 2);
    CHECK(std::ranges::count_if(all, [](const run::SpawnRequest& r) { return r.spawnFunction.empty(); }) == 1);

    // a name that isn't a pattern needs a script to look in
    CHECK_THROWS(run::loadWavePlan(writeTempFile("meteorship_waves_bad_spawn.json",
                                            R"({"waves": [{ "entries": [{ "enemy": "scout", "spawn": "sprial" }] }]})")));
}
