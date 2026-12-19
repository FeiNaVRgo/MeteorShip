#ifndef METEORSHIP_BODIES_H
#define METEORSHIP_BODIES_H

// Bodies: things lying in space whose kinds are defined in Lua with bodies.define (rocks,
// black holes, whatever a script comes up with; CUSTOM_ENTITIES.md, Bodies). C++ only
// supplies the parts a kind's make function puts together (Immovable, GravityWell,
// Horizon, GravityLens, and every other component), and makes, saves and remakes them.

#include <cstdint>
#include <string>
#include <string_view>

#include <SFML/System/Vector2.hpp>
#include <sol/sol.hpp>

#include "engine/ECS/Placement.h"
#include "engine/ECS/Entity.h"
#include "engine/Scripting/LuaMarks.h"
#include "engine/Spatial/EntityMakers.h"

namespace ms::engine {
    class World;
}
namespace ms::engine::scripting {
    class ScriptManager;
}

namespace ms::world {
    // How far a body reaches at scale 1 when its kind doesn't say ("radius"), in px
    inline constexpr float DefaultBodyRadius = 32.f;

    // What a body kind's make and on_death functions get (Lua: BodyContext).
    struct BodyContext {
        engine::World* world = nullptr;
        engine::ecs::Entity entity = engine::ecs::NullEntity;
        std::string kind;
        float scale = 1.f;
        std::uint64_t seed = 0;
        MS_LUA_MAYBE engine::ecs::Entity killer = engine::ecs::NullEntity; // on_death: who killed it, when known
    };

    // The kind bodies.define registered under that id, if any.
    [[nodiscard]] sol::optional<sol::table> bodyKind(sol::state_view lua, std::string_view id);

    // A body of that kind: an entity with a Transform (position, rotation), a Rigidbody
    // (velocity, spin) and a Body, then whatever the kind's make function adds, which runs
    // with the random stream seeded from placement.seed (0 picks one), so the same seed
    // makes the same body. Its kind's effects become its own (ActionEffects), and "spawn"
    // runs on it. NullEntity, logged once, when the kind is unknown or make fails.
    // (What bodyMaker runs; others make bodies through world::spawnBody.)
    engine::ecs::Entity makeBody(engine::World& world, engine::scripting::ScriptManager& scripts, const std::string& kind,
                                 sf::Vector2f position, engine::ecs::Placement placement);

    // Makes bodies from recipes (recipe_kind::Body, World/Spawners.h), for the world's makers.
    [[nodiscard]] engine::spatial::EntityMaker bodyMaker(engine::World& world, engine::scripting::ScriptManager& scripts);

    // Runs the kind's on_death for a body whose health ran out (nothing for anything else).
    void bodyDied(engine::World& world, engine::scripting::ScriptManager& scripts, engine::ecs::Entity entity,
                  engine::ecs::Entity killer);
}

#endif //METEORSHIP_BODIES_H
