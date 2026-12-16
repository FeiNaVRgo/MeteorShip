#ifndef METEORSHIP_LUA_SETTINGS_BINDINGS_H
#define METEORSHIP_LUA_SETTINGS_BINDINGS_H

// What the settings screen needs from Lua (scripts/lua/ui/settings.lua), in a file of its
// own so it compiles apart:
//
//   settings.graphics / .window / .audio / .gameplay / .display
//                                each part's values by their names in settings.json
//                                (settings.graphics.bloom, settings.window.vsync...); change
//                                some, then show them with the part's apply below
//   settings:apply_graphics(), apply_window(), apply_audio(), apply_display()
//                                show the part's values (apply_window makes the window anew
//                                when fullscreen changed)
//   settings:reset(part)         "graphics" (the drawing GPU stays), "window", "audio",
//                                "gameplay", "display" or "controls" back to its defaults, shown
//   settings:save()              settings.json written now (it is also written at the close)
//   settings:window_sizes()      sizes a window can have, the biggest first: { width, height }
//   settings.volume              0..1; setting it changes the sound at once
//   settings:gpus()              the GPUs that can draw, fastest first (empty when unknown)
//   settings.gpu                 which of them draws from the next start: 1 = the fastest
//   settings.renderer            the GPU drawing now
//   settings.restart_needed      true while settings.gpu isn't the GPU drawing now
//   settings.opencl              collision can run on a GPU in this build
//   settings:collision_gpus()    the GPUs collision can run on
//   settings.collision           0 = the CPU, n = collision_gpus()[n]; a GPU that fails to
//                                start leaves it on the CPU
//   controls.list()              the player's actions (game/Ship/Controls.h), in order
//   controls.input(action)       its key or button's name ("W", "MouseLeft")
//   controls.label(name)         that name as the HUD shows it ("SHIFT", "MOUSE L")
//   controls.is_input(name)      the name is a key or mouse button
//   controls.bind(action, name)  true and the action that took the old input in exchange
//                                (or nil); false for a name that is no input
//   controls.reset()             every action on its default
//   controls.is_down(action)     held now (for ship controllers)
//   audio.play(name [, volume [, pitch_jitter]])   a sound from assets/sounds

#include <sol/forward.hpp>

namespace ms {
    class Game;
}

namespace ms::screens {
    void lua_settings_bind(sol::state& lua, Game& game);
}

#endif //METEORSHIP_LUA_SETTINGS_BINDINGS_H
