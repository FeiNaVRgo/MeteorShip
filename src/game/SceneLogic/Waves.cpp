#include "game/SceneLogic/Waves.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

#include <array>
#include <numbers>

#include "engine/Utility/Json.h"
#include "engine/Utility/Math.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Random.h"

namespace ms::scene_logic {
    WavePlan loadWavePlan(const std::filesystem::path& path) {
        try {
            const auto object = engine::utility::json::readObjectFile(path, "wave file");
            const engine::utility::json::Reader root(object, path.string());
            WavePlan plan;
            plan.loopHealthScale = std::max(1.f, root.get("loop_health_scale", plan.loopHealthScale));
            plan.loopCountScale = std::max(1.f, root.get("loop_count_scale", plan.loopCountScale));
            plan.script = root.get<std::string>("script", {});

            for (const auto& waveObject : root.required<std::vector<engine::utility::json::Object>>("waves")) {
                const engine::utility::json::Reader waveReader(waveObject, path.string());
                Wave wave;
                wave.pause = std::max(0.f, waveReader.get("pause", wave.pause));
                for (const auto& entryObject : waveReader.required<std::vector<engine::utility::json::Object>>("entries")) {
                    const engine::utility::json::Reader entry(entryObject, path.string());
                    const WaveEntry defaults;
                    WaveEntry parsed{
                        .enemy = entry.required<std::string>("enemy"),
                        .count = std::max(0, static_cast<int>(entry.get("count", 1.f))),
                        .delay = std::max(0.f, entry.get("delay", defaults.delay)),
                        .interval = std::max(0.f, entry.get("interval", defaults.interval)),
                    };
                    // "ring", "edge", "formation", or a Lua function from the file's "script"
                    const auto spawn = entry.get<std::string>("spawn", "ring");
                    if (const auto pattern = engine::utility::enumFromName<SpawnPattern>(spawn)) {
                        parsed.spawn = *pattern;
                    } else if (plan.script.empty()) {
                        entry.fail("unknown spawn '" + spawn + "' (use ring, edge, formation, or a Lua function "
                                   "from a \"script\" in the wave file)");
                    } else {
                        parsed.spawnFunction = spawn;
                    }
                    wave.entries.push_back(std::move(parsed));
                }
                plan.waves.push_back(std::move(wave));
            }
            return plan;
        } catch (const std::exception& error) {
            throw std::runtime_error("bad wave file " + path.string() + ": " + error.what());
        }
    }

    sf::Vector2f spawnPosition(const SpawnRequest& request, const sf::View& camera, engine::utility::Random& random,
                               const SpawnLayout& layout) {
        const sf::Vector2f center = camera.getCenter();
        // half the visible rect plus the margin: anything on this rect is just off screen
        const sf::Vector2f half = camera.getSize() / 2.f + sf::Vector2f(layout.margin, layout.margin);

        // outward direction and the direction along each side (top, right, bottom, left)
        constexpr std::array<sf::Vector2f, 4> outward{{{0.f, -1.f}, {1.f, 0.f}, {0.f, 1.f}, {-1.f, 0.f}}};
        constexpr std::array<sf::Vector2f, 4> along{{{1.f, 0.f}, {0.f, 1.f}, {1.f, 0.f}, {0.f, 1.f}}};
        const auto side = static_cast<std::size_t>(request.side & 3);
        const float sideDistance = side % 2 == 0 ? half.y : half.x; // centre to this side
        const float sideLength = side % 2 == 0 ? half.x : half.y;   // half the side's length

        switch (request.pattern) {
            case SpawnPattern::Ring: {
                const auto direction = engine::utility::directionFromAngle(
                    sf::radians(random.uniform() * 2.f * std::numbers::pi_v<float>));
                // stretch the direction until it meets the rect around the view
                return center + direction * engine::utility::distanceToRectEdge(direction, half);
            }
            case SpawnPattern::Edge:
                return center + outward[side] * sideDistance + along[side] * (random.uniform(-1.f, 1.f) * sideLength);
            case SpawnPattern::Formation: {
                const int columns = std::min(layout.formationColumns, std::max(1, request.groupSize));
                const int column = request.index % columns;
                const int row = request.index / columns;
                const float offset =
                    (static_cast<float>(column) - static_cast<float>(columns - 1) / 2.f) * layout.formationSpacing;
                const float depth = sideDistance + static_cast<float>(row) * layout.formationSpacing;
                return center + outward[side] * depth + along[side] * offset;
            }
        }
        return center + sf::Vector2f(half.x, 0.f);
    }

    void WaveDirector::resume(WavePlan newPlan, const Progress& progress) {
        reset(std::move(newPlan));
        if (plan.waves.empty()) return;
        waveIndex = progress.waveIndex;
        loop = std::max(0, progress.loop);
        if (waveIndex >= plan.waves.size()) {
            waveIndex = 0;
            ++loop;
        }
        wavesStarted = std::max(0, progress.wavesStarted);
        inPause = true;
        pauseLeft = std::max(0.f, progress.pauseLeft);
    }

    void WaveDirector::reset(WavePlan newPlan) {
        plan = std::move(newPlan);
        waveIndex = 0;
        loop = 0;
        wavesStarted = 0;
        inPause = true;
        pauseLeft = plan.waves.empty() ? 0.f : plan.waves.front().pause;
        waveTime = 0.f;
        entries.clear();
    }

    void WaveDirector::startWave() {
        const auto& wave = plan.waves[waveIndex];
        const float countScale = std::pow(plan.loopCountScale, static_cast<float>(loop));
        auto& random = engine::utility::random();
        entries.clear();
        for (const auto& entry : wave.entries) {
            entries.push_back({
                .total = static_cast<int>(std::lround(static_cast<float>(entry.count) * countScale)),
                .spawned = 0,
                .nextAt = entry.delay,
                .side = random.integer(0, 3)
            });
        }
        waveTime = 0.f;
        inPause = false;
        ++wavesStarted;
        engine::logging::info("Wave {} started", wavesStarted);
    }

    bool WaveDirector::everythingSpawned() const {
        return std::ranges::all_of(entries, [](const EntryState& e) { return e.spawned >= e.total; });
    }

    void WaveDirector::update(const float deltaTime, const std::size_t enemiesAlive,
                              std::vector<SpawnRequest>& spawns) {
        if (plan.waves.empty()) return;

        if (inPause) {
            pauseLeft -= deltaTime;
            if (pauseLeft > 0.f) return;
            startWave();
        }

        waveTime += deltaTime;
        const auto& wave = plan.waves[waveIndex];
        const float healthScale = std::pow(plan.loopHealthScale, static_cast<float>(loop));
        for (std::size_t i = 0; i < entries.size(); ++i) {
            auto& state = entries[i];
            const auto& entry = wave.entries[i];
            while (state.spawned < state.total && waveTime >= state.nextAt) {
                spawns.push_back({
                    .enemy = entry.enemy,
                    .pattern = entry.spawn,
                    .index = state.spawned,
                    .groupSize = state.total,
                    .side = state.side,
                    .healthScale = healthScale,
                    .spawnFunction = entry.spawnFunction
                });
                ++state.spawned;
                // a formation arrives in one go
                if (entry.spawn != SpawnPattern::Formation) state.nextAt += entry.interval;
            }
        }

        // spawns requested this step aren't in the world yet, so they count as alive
        if (!spawns.empty() || !everythingSpawned() || enemiesAlive > 0) return;

        ++waveIndex;
        if (waveIndex >= plan.waves.size()) {
            waveIndex = 0;
            ++loop;
            engine::logging::info("All waves cleared; starting again, harder (round {})", loop + 1);
        }
        inPause = true;
        pauseLeft = plan.waves[waveIndex].pause;
    }
}
