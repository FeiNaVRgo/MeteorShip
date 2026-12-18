#ifndef METEORSHIP_ENGINE_LUA_EVENT_BINDINGS_H
#define METEORSHIP_ENGINE_LUA_EVENT_BINDINGS_H

#include <string>

#include <sol/forward.hpp>

namespace sf {
    class Event;
}

struct lua_State;

namespace ms::engine {
    struct EventType;
}

namespace ms::engine::scripting {
    // Lua listens to events. The EventBus type (a game hands Lua its bus, MeteorShip as
    // game.event_handler) gets on_<name>(fn) for every marked event (MS_EVENT,
    // engine/Events/EventMark.h) and every SFML window event, and on(name, fn); a listener
    // gets a table of the event's fields (engine/Core/FieldInfo.h). `events` lists them:
    // events.<name> = { the event's field names }. Run after lua_sfml_bind.
    void lua_event_bind(sol::state& lua);

    // Pushes the event (`data`, of that type) as the table a listener gets: what a game's
    // own Lua calls hand out (an effect list's "lua" effect).
    void push_event_table(lua_State* L, const EventType& type, const void* data);

    // Pushes a window event as the table its on_<name> listeners get, and returns the name
    // ("key_pressed"); pushes nothing and returns "" for a kind Lua doesn't hear.
    std::string push_window_event(lua_State* L, const sf::Event& event);
}

#endif // METEORSHIP_ENGINE_LUA_EVENT_BINDINGS_H
