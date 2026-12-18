#ifndef METEORSHIP_EVENTMARK_H
#define METEORSHIP_EVENTMARK_H

// Marks an event struct as one Lua can listen to. Nothing else is needed: the first time
// C++ names the event (raises it, listens to it), the event registry describes it with its
// fields (engine/Events/Event.h), and the Lua bindings give it
// game.event_handler:on_<lua_name>(fn) (engine/Scripting/lua_event_bindings.h). No list.
//
//   struct MS_EVENT EntityDied {
//       engine::ecs::Entity entity;
//       MS_LUA_MAYBE engine::ecs::Entity killer; // nil in Lua when nobody is credited
//   };
//   struct MS_EVENT_WITH(.lua_name = "wave_begun") WaveStarted { int wave; };
//   struct MS_EVENT_WITH(.effects = "hit") EntityDamaged { ... };   // World::raise plays "hit"
//
// `.effects` names what a game plays the moment the event is raised (World::raise; in
// MeteorShip an effect list of actions.json, game/Drawing/Actions.h).
// An unmarked event stays C++'s own. Fields follow the field marks of
// engine/Scripting/LuaMarks.h (MS_LUA_HIDDEN, MS_LUA_NAME, MS_LUA_MAYBE). Like the component
// marks, these are C++26 annotations that only GCC reads; for clang (clangd) they are empty.

#include "engine/Core/MarkName.h"
#include "engine/Scripting/LuaMarks.h"

namespace ms::engine {
    struct EventMark {
        core::MarkName lua_name{}; // on_<lua_name>; empty: its name in snake_case
        core::MarkName effects{};  // what the game plays when it is raised; empty: nothing
    };
}

#if defined(__cpp_impl_reflection)
#define MS_EVENT [[=::ms::engine::EventMark{}]]
#define MS_EVENT_WITH(...) [[=::ms::engine::EventMark{__VA_ARGS__}]]
#else
#define MS_EVENT
#define MS_EVENT_WITH(...)
#endif

#endif //METEORSHIP_EVENTMARK_H
