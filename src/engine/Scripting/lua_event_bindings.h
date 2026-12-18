#ifndef METEORSHIP_ENGINE_LUA_EVENT_BINDINGS_H
#define METEORSHIP_ENGINE_LUA_EVENT_BINDINGS_H

#include <sol/forward.hpp>

namespace ms::engine::scripting {
    // Lua listens to events. The EventBus type (a game hands Lua its bus, MeteorShip as
    // game.event_handler) gets on_<name>(fn) for every marked event (MS_EVENT,
    // engine/Events/EventMark.h) and every SFML window event, and on(name, fn); a listener
    // gets a table of the event's fields (engine/Core/FieldInfo.h). `events` lists them:
    // events.<name> = { the event's field names }. Run after lua_sfml_bind.
    void lua_event_bind(sol::state& lua);
}

#endif // METEORSHIP_ENGINE_LUA_EVENT_BINDINGS_H
