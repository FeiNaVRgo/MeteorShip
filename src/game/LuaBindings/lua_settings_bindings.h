#ifndef METEORSHIP_LUA_SETTINGS_BINDINGS_H
#define METEORSHIP_LUA_SETTINGS_BINDINGS_H

// What the settings screens need from Lua (scripts/lua/ui/settings.lua and
// graphics_settings.lua), in a file of its own so it compiles apart:
//
//   settings.volume              0..1; setting it changes the sound at once
//   settings.graphics            the GRAPHICS page's values (bloom, bloom_intensity, vignette,
//                                screen_effects, lighting, ambient, normal_maps,
//                                normal_strength); change some, then settings:apply_graphics()
//   settings:apply_graphics()    shows the graphics values
//   settings:reset_graphics()    the GRAPHICS page's defaults, shown (the drawing GPU stays)
//   settings:gpus()              the GPUs that can draw, fastest first (empty when unknown)
//   settings.gpu                 which of them draws from the next start: 1 = the fastest
//   settings.renderer            the GPU drawing now
//   settings.restart_needed      true while settings.gpu isn't the GPU drawing now
//   settings.opencl              collision can run on a GPU in this build
//   settings:collision_gpus()    the GPUs collision can run on
//   settings.collision           0 = the CPU, n = collision_gpus()[n]; a GPU that fails to
//                                start leaves it on the CPU
//   audio.play(name [, volume [, pitch_jitter]])   a sound from assets/sounds
//
// Every change is saved to settings.json when the game closes.

#include <sol/forward.hpp>

namespace ms {
    class Game;
}

namespace ms::scripting {
    void lua_settings_bind(sol::state& lua, Game& game);
}

#endif //METEORSHIP_LUA_SETTINGS_BINDINGS_H
