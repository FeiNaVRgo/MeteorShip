#ifndef METEORSHIP_LUA_EFFECTS_BINDINGS_H
#define METEORSHIP_LUA_EFFECTS_BINDINGS_H

// Lua's `effects` table: shaders on entities and on the screen, flashes of light, and
// playing effect lists (see SHADERS.md). Every call works on the current world and
// throws when there is none (in the menus). To hear what happens (a hit, a death, a
// script's effects.trigger), listen to its event: game.event_handler:on_<name>.
//
//   effects.trigger(list, entity_or_nil [, x, y])   plays that effect list (a ScriptAction event)
//   effects.shader(entity, name [, { duration = 0.3, uniforms = { ... } }])  -> bool
//   effects.material(entity, name [, { uniforms = { ... } }])               -> bool
//   effects.material_uniform(entity, uniform, value)                        -> bool
//   effects.clear(entity)
//   effects.screen(name [, { duration = 0.5, x = .., y = .., follow = entity, stack = false, uniforms = { ... } }]) -> id
//   effects.stop_screen(id)
//   effects.flash(x, y [, { color = Color(..) or {r, g, b}, radius = 150, intensity = 2,
//                           duration = 0.3, flicker = 0, fade = "quadratic" }]) -> entity
//   effects.sprite(name, x, y [, { scale = 1, glow = 1 }])  a one-shot animation ("Explosion")
//   effects.sound(name [, volume])                             a sound from assets/sounds
//   effects.screen_uniform(id, uniform, value)                              -> bool
//   effects.every_frame(function(dt) ... end)                               -> id
//   effects.off(id)
//   effects.reload()   shaders, actions.json and look.json again (like F5, without scripts)
//
// A uniform value is a number, {x, y}, {x, y, z}, {x, y, z, w}, a Vector2f, a Color
// (sent as 0..1 rgba) or the name of a texture.

#include <sol/forward.hpp>

namespace ms {
    class Game;
}

namespace ms::drawing {
    void lua_effects_bind(sol::state& lua, Game& game);
}

#endif //METEORSHIP_LUA_EFFECTS_BINDINGS_H
