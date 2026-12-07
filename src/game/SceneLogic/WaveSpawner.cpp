#include "game/SceneLogic/WaveSpawner.h"

#include <exception>

#include "engine/Components/ChunkMember.h"
#include "engine/ECS/World.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Random.h"
#include "game/Components/Enemy.h"
#include "game/Game.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/EntityFactory.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Queries.h"

namespace ms::scene_logic {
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
            engine::logging::warn("No enemy definitions loaded; the main scene starts without enemies");
            return {};
        }
        try {
            auto plan = loadWavePlan(engine::utility::dataPath(waveFilePath));
            if (plan.waves.empty()) engine::logging::warn("{} has no waves", waveFilePath);
            return plan;
        } catch (const std::exception& error) {
            engine::logging::error("{}; using a single endless wave instead", error.what());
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
            const auto waveEnemies = ecs.count<components::Enemy>() -
                                     ecs.count<components::Enemy, engine::components::ChunkMember>();
            director.update(deltaTime, waveEnemies, requests);
        }
        if (director.waveNumber() != announcedWave) {
            announcedWave = director.waveNumber();
            // its sound and look are in actions.json
            systems::triggerAction(world, "wave_start", engine::ecs::NullEntity);
            world.getEventDispatcher().push(engine::Event::WaveStarted{.wave = announcedWave});
        }
        spawnRequested(ship);
    }

    void WaveSpawner::spawnRequested(const engine::ecs::Entity ship) {
        const auto facing = systems::positionOf(world.getECS(), ship);
        for (const auto& request : requests) {
            const auto* definition = catalog.findEnemy(request.enemy);
            if (!definition) break;
            try {
                // a Lua spawn function's place, or the entry's pattern (E6)
                std::optional<sf::Vector2f> position;
                if (!request.spawnFunction.empty()) position = luaSpawnPosition(request, ship);
                if (!position) position = spawnPosition(request, world.getCamera(), engine::utility::random());
                factory.createEnemy(*definition, *position, request.healthScale, facing);
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Error>(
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
                engine::logging::writeOnce<engine::logging::Level::Error>(what + " load", "{}: {}", what, error.what());
                return std::nullopt;
            }
        }
        if (!function.defined()) {
            if (!function.isDisabled()) {
                engine::logging::writeOnce<engine::logging::Level::Warn>(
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
        if (const auto position = systems::positionOf(world.getECS(), ship)) context["ship"] = *position;
        const auto result = function.call(what, context);
        if (!result) return std::nullopt;
        if (result->get_type() == sol::type::userdata && result->get<sol::object>().is<sf::Vector2f>()) {
            return result->get<sf::Vector2f>();
        }
        engine::logging::writeOnce<engine::logging::Level::Warn>(
            what + " answer", "{} must return an sf.Vector2f; using ring spawns", what);
        return std::nullopt;
    }
}
