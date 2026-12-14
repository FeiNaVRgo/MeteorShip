#ifndef METEORSHIP_WAVESPAWNER_H
#define METEORSHIP_WAVESPAWNER_H

// The run's waves, played out in the world. The WaveDirector says what to spawn and
// when; this creates the enemies where their pattern or the wave file's Lua spawn
// function puts them, and announces each new wave ("wave_start" in actions.json and
// the WaveStarted event).

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Scripting/LuaScripts.h"
#include "game/Run/Waves.h"

namespace ms {
    class Game;
}

namespace ms::engine {
    class World;
}

namespace ms::content {
    class Catalog;
    class EntityFactory;
}

namespace ms::run {
    class WaveSpawner {
        Game& game;
        engine::World& world;
        const content::Catalog& catalog;
        content::EntityFactory& factory;

        WaveDirector director;
        std::vector<SpawnRequest> requests;
        // the wave file's Lua spawn functions by name, found on first use
        std::unordered_map<std::string, engine::scripting::LuaFunctionRef> spawnFunctions;
        int announcedWave = 0;

        // ship: the player's, for the enemies to face and the spawn functions to see
        void spawnRequested(engine::ecs::Entity ship);
        // the wave file, or one endless wave of the first enemy when it can't be read (logged)
        [[nodiscard]] WavePlan readPlan() const;
        // where a Lua spawn function puts this enemy; nullopt (logged once) when it can't say
        std::optional<sf::Vector2f> luaSpawnPosition(const SpawnRequest& request, engine::ecs::Entity ship);

    public:
        WaveSpawner(Game& game, engine::World& world, const content::Catalog& catalog, content::EntityFactory& factory)
            : game(game), world(world), catalog(catalog), factory(factory) {}

        // back to the first wave. The wave file is read every time, so edits show up on
        // Restart; one endless wave of the first enemy when it can't be read.
        void start();
        // A saved run: the wave file read as start() reads it, then picked up between waves
        // where the run was (the next wave isn't announced again).
        void resume(const WaveDirector::Progress& progress);
        // One simulation step. holdBack (the shop is open) keeps the next wave from
        // starting; ship is the player's ship, or NullEntity.
        void update(float deltaTime, bool holdBack, engine::ecs::Entity ship);

        [[nodiscard]] const WaveDirector& getDirector() const { return director; }
    };
}

#endif //METEORSHIP_WAVESPAWNER_H
