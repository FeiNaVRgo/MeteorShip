#ifndef METEORSHIP_WAVES_H
#define METEORSHIP_WAVES_H

// Enemy waves, read from assets/waves/default.json. The WaveDirector only keeps
// time and says what to spawn, spawnPosition says where, and WaveSpawner creates the enemies.

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Utility/Random.h"

namespace ms::scene_logic {
    enum class SpawnPattern {
        Ring,      // one by one at random points just outside the view
        Edge,      // one by one along one side of the view
        Formation  // all at once, in a block just outside one side
    };

    struct WaveEntry {
        std::string enemy;            // enemy definition id, e.g. "scout"
        int count = 1;
        float delay = 0.f;            // seconds after the wave starts
        float interval = 0.3f;        // seconds between spawns (ring and edge)
        SpawnPattern spawn = SpawnPattern::Ring;
        // "spawn" naming a Lua function of the wave file's "script" instead of a pattern:
        // it places each enemy (WaveSpawner calls it; `spawn` is the fallback)
        std::string spawnFunction;
    };

    struct Wave {
        std::vector<WaveEntry> entries;
        float pause = 3.f;            // seconds of calm before this wave starts
    };

    struct WavePlan {
        std::vector<Wave> waves;
        // after the last wave the list starts again, harder each time round
        float loopHealthScale = 1.25f;
        float loopCountScale = 1.25f;
        // "script": where entries' spawn functions are (a path in the game folder)
        std::string script;
    };

    // Throws std::runtime_error with the file name if the file is missing or malformed.
    WavePlan loadWavePlan(const std::filesystem::path& path);

    struct SpawnRequest {
        std::string enemy;
        SpawnPattern pattern = SpawnPattern::Ring;
        int index = 0;                // position within the entry (formations lay out by it)
        int groupSize = 1;            // how many this entry spawns in total
        int side = 0;                 // 0 top, 1 right, 2 bottom, 3 left (edge and formation)
        float healthScale = 1.f;
        std::string spawnFunction;    // the entry's Lua spawn function, if it has one
    };

    // how spawn positions are laid out around the view
    struct SpawnLayout {
        float margin = 64.f;           // px outside the visible rect
        float formationSpacing = 48.f; // px between ships in a formation
        int formationColumns = 6;
    };

    // Where a requested enemy appears: just outside what the camera shows, on a ring,
    // along one side, or in a formation block (see SpawnPattern).
    [[nodiscard]] sf::Vector2f spawnPosition(const SpawnRequest& request, const sf::View& camera,
                                             engine::utility::Random& random, const SpawnLayout& layout = {});

    class WaveDirector {
        struct EntryState {
            int total = 0;
            int spawned = 0;
            float nextAt = 0.f;
            int side = 0;
        };

        WavePlan plan;
        std::size_t waveIndex = 0;
        int loop = 0;
        int wavesStarted = 0;
        bool inPause = true;
        float pauseLeft = 0.f;
        float waveTime = 0.f;
        std::vector<EntryState> entries;

        void startWave();
        [[nodiscard]] bool everythingSpawned() const;

    public:
        // Where the run is between two waves, as a saved run keeps it.
        struct Progress {
            std::size_t waveIndex = 0; // the next wave in the plan
            int loop = 0;              // times round the plan
            int wavesStarted = 0;      // waveNumber()
            float pauseLeft = 0.f;     // seconds until the next wave starts
        };

        // starts over from the first wave, with its pause
        void reset(WavePlan newPlan);
        // Picks up a saved run between two waves: the pause before the next one. A wave
        // index past the plan (a wave file that got shorter) starts the plan's next round.
        void resume(WavePlan newPlan, const Progress& progress);
        // where the run is now; meant for between waves (a wave under way starts over)
        [[nodiscard]] Progress progress() const { return {waveIndex, loop, wavesStarted, pauseLeft}; }

        // Advances the timers by one step. enemiesAlive is the number of enemies in
        // the world right now; a wave ends once all of it has spawned and none is left.
        void update(float deltaTime, std::size_t enemiesAlive, std::vector<SpawnRequest>& spawns);

        [[nodiscard]] bool empty() const { return plan.waves.empty(); }
        // 1 for the first wave, counting on through every loop; 0 before the first starts
        [[nodiscard]] int waveNumber() const { return wavesStarted; }
        [[nodiscard]] bool betweenWaves() const { return inPause; }
        [[nodiscard]] float pauseRemaining() const { return inPause ? pauseLeft : 0.f; }
        // the plan's "script", where its spawn functions are
        [[nodiscard]] const std::string& script() const { return plan.script; }
    };
}

#endif //METEORSHIP_WAVES_H
