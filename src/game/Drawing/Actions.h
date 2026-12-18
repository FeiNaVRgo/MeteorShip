#ifndef METEORSHIP_ACTIONS_H
#define METEORSHIP_ACTIONS_H

// Effect lists (Content/ActionTable.h, SHADERS.md) played when events are raised, and the
// calls behind them that Lua uses too.
//
// An event marked MS_EVENT_WITH(.effects = "<list>") plays that list the moment it is
// raised (World::raise), before it is queued for its listeners. The event's fields say how,
// by their names:
//   entity    the subject: its own "effects" table comes first, then the defaults of
//             actions.json ("player_<list>" before "<list>" for the player's ship)
//   position  where it happens (a sf::Vector2f); without one, where the subject is
//   scale     what sprite effects are scaled by (a float; 1 without one)
//   effects   a const content::ActionTable* looked at before the subject's own (a turret's
//             muzzle flash, a black hole's swallow), read only while the event is raised
//   action    a core::Name naming the list itself (ScriptAction, Lua's effects.trigger),
//             with `placed` (a bool) saying whether `position` holds a place
// A "lua" effect gets (subject, x, y, list, event) with the event as a table of its fields.
// The events and their lists: game/*/...Events.h; their names are actions.json's keys.

#include <memory>
#include <optional>
#include <string_view>

#include <SFML/System/Vector2.hpp>

#include "engine/Graphics/Light.h"
#include "game/Content/ActionTable.h"
#include "engine/ECS/Entity.h"
#include "engine/Graphics/ShaderEffect.h"

namespace ms::engine {
    class World;
}

namespace ms {
    class Game;
}

namespace ms::engine::assets {
    class AssetManager;
}
namespace ms::drawing {
    // Plays the effects of every event raised in the world from now on (World::raise);
    // the game calls it once for each world it makes.
    void playEffectsOnEvents(engine::World& world);

    // A ShaderEffect for the named shader asset; shader is nullptr (and a warning is
    // logged once) when there is no such shader.
    [[nodiscard]] engine::graphics::ShaderEffect makeShaderEffect(engine::World& world, std::string_view shaderName, float duration,
                                                          const std::vector<content::UniformSpec>& uniforms = {});
    [[nodiscard]] engine::graphics::ShaderEffect makeShaderEffect(engine::assets::AssetManager& assets, std::string_view shaderName,
                                                          float duration,
                                                          const std::vector<content::UniformSpec>& uniforms = {});

    // Calls every Lua effects.every_frame(fn) function with the frame time.
    void runFrameHooks(Game& game, float deltaTime);

    // a timed shader on the entity; false if it has nothing to draw or the shader is missing
    bool addEntityShader(engine::World& world, engine::ecs::Entity entity, engine::graphics::ShaderEffect effect);
    // a shader the entity keeps until clearEntityShaders
    bool setEntityMaterial(engine::World& world, engine::ecs::Entity entity, engine::graphics::ShaderEffect effect);
    void clearEntityShaders(engine::World& world, engine::ecs::Entity entity);

    // A full-screen shader. Unless `stack`, a running effect with the same shader is
    // restarted instead of adding a second. Returns its id (0 if it didn't start, or
    // when the player turned screen effects off).
    int addScreenShader(engine::World& world, engine::graphics::ShaderEffect effect, bool stack = false);

    // a light at `position` that fades out over `duration` seconds
    engine::ecs::Entity flashLight(engine::World& world, sf::Vector2f position, engine::graphics::Light light, float duration);
}

#endif //METEORSHIP_ACTIONS_H
