#include "Waves.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

#include <boost/json.hpp>

#include "Utility/Log.h"
#include "Utility/Random.h"

namespace ms::scene_logic {
    namespace {
        float number(const boost::json::object& object, const char* key, const float fallback) {
            const auto* value = object.if_contains(key);
            if (!value) return fallback;
            if (!value->is_number()) throw std::runtime_error(std::string("'") + key + "' must be a number");
            return static_cast<float>(value->to_number<double>());
        }

        SpawnPattern pattern(const boost::json::object& object) {
            const auto* value = object.if_contains("spawn");
            if (!value) return SpawnPattern::Ring;
            if (!value->is_string()) throw std::runtime_error("'spawn' must be a string");
            const auto text = value->as_string();
            if (text == "ring") return SpawnPattern::Ring;
            if (text == "edge") return SpawnPattern::Edge;
            if (text == "formation") return SpawnPattern::Formation;
            throw std::runtime_error("unknown spawn pattern '" + std::string(text) +
                                     "' (use ring, edge or formation)");
        }
    }

    WavePlan loadWavePlan(const std::filesystem::path& path) {
        std::ifstream file(path);
        if (!file) throw std::runtime_error("could not open wave file " + path.string());
        std::stringstream contents;
        contents << file.rdbuf();

        try {
            const auto root = boost::json::parse(contents.str()).as_object();
            WavePlan plan;
            plan.loopHealthScale = std::max(1.f, number(root, "loop_health_scale", plan.loopHealthScale));
            plan.loopCountScale = std::max(1.f, number(root, "loop_count_scale", plan.loopCountScale));

            for (const auto& waveValue : root.at("waves").as_array()) {
                const auto& waveObject = waveValue.as_object();
                Wave wave;
                wave.pause = std::max(0.f, number(waveObject, "pause", wave.pause));
                for (const auto& entryValue : waveObject.at("entries").as_array()) {
                    const auto& entryObject = entryValue.as_object();
                    WaveEntry entry;
                    entry.enemy = std::string(entryObject.at("enemy").as_string());
                    entry.count = std::max(0, static_cast<int>(number(entryObject, "count", 1.f)));
                    entry.delay = std::max(0.f, number(entryObject, "delay", 0.f));
                    entry.interval = std::max(0.f, number(entryObject, "interval", entry.interval));
                    entry.spawn = pattern(entryObject);
                    wave.entries.push_back(std::move(entry));
                }
                plan.waves.push_back(std::move(wave));
            }
            return plan;
        } catch (const std::exception& error) {
            throw std::runtime_error("bad wave file " + path.string() + ": " + error.what());
        }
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
        std::uniform_int_distribution side(0, 3);
        entries.clear();
        for (const auto& entry : wave.entries) {
            entries.push_back({
                .total = static_cast<int>(std::lround(static_cast<float>(entry.count) * countScale)),
                .spawned = 0,
                .nextAt = entry.delay,
                .side = side(utility::random().engine())
            });
        }
        waveTime = 0.f;
        inPause = false;
        ++wavesStarted;
        logging::info("Wave {} started", wavesStarted);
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
                    .healthScale = healthScale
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
            logging::info("All waves cleared; starting again, harder (round {})", loop + 1);
        }
        inPause = true;
        pauseLeft = plan.waves[waveIndex].pause;
    }
}
