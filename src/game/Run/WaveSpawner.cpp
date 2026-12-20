#include "game/Run/WaveSpawner.h"
#include "game/Run/RunEvents.h"

#include <exception>

#include "engine/Spatial/ChunkMember.h"
#include "engine/ECS/World.h"
#include "engine/Files/DataPath.h"
#include "engine/Core/Log.h"
#include "engine/Core/Random.h"
#include "game/Enemies/Enemy.h"
#include "game/Game.h"
#include "game/Content/Catalog.h"
#include "game/Content/EntityFactory.h"
#include "game/Combat/Queries.h"

namespace ms::run {
    namespace {
        constexpr auto waveFilePath = "assets/waves/default.json";

        // used when the wave file can't be read: one endless ring wave of the first enemy
        WavePlan fallbackWavePlan(const std::string& enemy) {
            WavePlan plan;
            plan.waves.push_back(Wave{
                .entries = {WaveEntry{.enemy = enemy, .count = 8, .delay = 0.f, .interval = 0.5f,
                                      .spawn = SpawnPattern::Ring}},
                .pause = 2.f});
            return plan;
        }
    }

    WavePlan WaveSpawner::readPlan() const {
        if (catalog.getEnemies().empty()) {
            engine::log::warn("No enemy definitions loaded; the main scene starts without enemies");
            return {};
        }
        try {
            auto plan = loadWavePlan(engine::files::dataPath(waveFilePath));
            if (plan.waves.empty()) engine::log::warn("{} has no waves", waveFilePath);
            return plan;
        } catch (const std::exception& error) {
            engine::log::error("{}; using a single endless wave instead", error.what());
            return fallbackWavePlan(catalog.getEnemies().front().id);
        }
    }

    void WaveSpawner::start() {
        requests.clear();
        spawnFunctions.clear();
        announcedWave = 0;
        director.reset(readPlan());
    }

    void WaveSpawner::resume(const WaveDirector::Progress& progress) {
        requests.clear();
        spawnFunctions.clear();
        director.resume(readPlan(), progress);
        // the wave it is at was announced before the run was saved
        announcedWave = director.waveNumber();
    }

    void WaveSpawner::update(const float deltaTime, const bool holdBack, const engine::ecs::Entity ship) {
        if (!holdBack) {
            // a chunk's own enemies (sentries waiting out in space) don't hold the next wave back
            auto& ecs = world.getECS();
            const auto waveEnemies = ecs.count<enemies::Enemy>() -
                                     ecs.count<enemies::Enemy, engine::spatial::ChunkMember>();
            director.update(deltaTime, waveEnemies, requests);
        }
        if (director.waveNumber() != announcedWave) {
            announcedWave = director.waveNumber();
            // its sound and look are "wave_start" effects in actions.json
            world.raise(run::WaveStarted{.wave = announcedWave});
        }
        spawnRequested(ship);
    }

    void WaveSpawner::spawnRequested(const engine::ecs::Entity ship) {
        const auto facing = combat::positionOf(world.getECS(), ship);
        for (const auto& request : requests) {
            const auto* definition = catalog.findEnemy(request.enemy);
            if (!definition) {
                // the first enemy stands in for an unknown one, so the wave isn't short of any
                if (catalog.getEnemies().empty()) break;
                definition = &catalog.getEnemies().front();
                engine::log::writeOnce<engine::log::Level::Warn>(
                    "wave enemy " + request.enemy, "Waves ask for unknown enemy '{}'; spawning '{}' instead",
                    request.enemy, definition->id);
            }
            try {
                // a Lua spawn function's place, or the entry's pattern (E6)
                std::optional<sf::Vector2f> position;
                if (!request.spawnFunction.empty()) position = luaSpawnPosition(request, ship);
                if (!position) position = spawnPosition(request, world.getCamera(), engine::core::random());
                factory.createEnemy(*definition, *position, request.healthScale, facing);
            } catch (const std::exception& error) {
                engine::log::writeOnce<engine::log::Level::Error>(
                    "spawn " + definition->id, "Failed to spawn enemy '{}': {}", definition->id, error.what());
            }
        }
        requests.clear();
    }

    std::optional<sf::Vector2f> WaveSpawner::luaSpawnPosition(const SpawnRequest& request, const engine::ecs::Entity ship) {
        const auto& name = request.spawnFunction;
        const std::string what = "wave spawn function '" + name + "'";
        auto& function = spawnFunctions[name];
        if (function.empty()) {
            try {
                function = game.getScripts().function(director.script(), name);
            } catch (const std::exception& error) {
                engine::log::writeOnce<engine::log::Level::Error>(what + " load", "{}: {}", what, error.what());
                return std::nullopt;
            }
        }
        if (!function.defined()) {
            if (!function.isDisabled()) {
                engine::log::writeOnce<engine::log::Level::Warn>(
                    what + " missing", "{} isn't defined in {}; using ring spawns", what, director.script());
            }
            return std::nullopt;
        }
        // what the function gets: the entry's spawn and the view (see CUSTOM_ENTITIES.md, Waves)
        const auto& camera = world.getCamera();
        sol::table context = game.getScripts().state().create_table();
        context["world"] = &world;
        context["enemy"] = request.enemy;
        context["index"] = request.index + 1;
        context["count"] = request.groupSize;
        context["side"] = request.side;
        context["center"] = camera.getCenter();
        context["view_size"] = camera.getSize();
        if (const auto position = combat::positionOf(world.getECS(), ship)) context["ship"] = *position;
        const auto answer = function.call(what, context);
        const auto position = answer.as<sf::Vector2f>();
        if (answer.ran() && !position) answer.mustReturn("an sf.Vector2f; using ring spawns");
        return position;
    }
}
