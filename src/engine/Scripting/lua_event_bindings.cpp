// lua_event_bind: see lua_event_bindings.h
#include "engine/Scripting/lua_event_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <sol/sol.hpp>

#include "engine/Core/FieldInfo.h"
#include "engine/Core/Log.h"
#include "engine/Core/Reflection.h"
#include "engine/Events/Event.h"
#include "engine/Events/EventBus.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaScripts.h"
#include "engine/Scripting/LuaValues.h"

namespace ms::engine::scripting {
    namespace {
        // an event type Lua listens to, with how to read its fields into a table
        struct LuaEvent {
            const EventType* type = nullptr;
            std::string luaName;
            std::vector<std::pair<std::string, LuaFieldAccess>> fields;
        };

        // the event's fields Lua can hold; one it can't is left out (logged)
        LuaEvent describe(const EventType& type, std::string luaName, const std::vector<core::FieldInfo>& fields) {
            LuaEvent event{.type = &type, .luaName = std::move(luaName), .fields = {}};
            for (const auto& field : fields) {
                if (field.hidden) continue;
                if (const auto access = lua_field_access(field)) {
                    event.fields.emplace_back(field.luaName, *access);
                } else {
                    log::warn("Lua: event {} leaves out its field {}: Lua has no way to hold a {} (see engine/Scripting/LuaValues.h)",
                              event.luaName, field.luaName, field.typeName);
                }
            }
            return event;
        }

        // every marked event C++ names (the registry), then SFML's window events
        std::vector<LuaEvent> luaEvents() {
            std::vector<LuaEvent> events;
            const auto add = [&events](LuaEvent event) {
                const auto same = std::ranges::find(events, event.luaName, &LuaEvent::luaName);
                if (same != events.end()) {
                    log::error("Lua: events {} and {} are both on_{}; give one another name (MS_EVENT_WITH(.lua_name = ...))",
                               same->type->fullName, event.type->fullName, event.luaName);
                    return;
                }
                events.push_back(std::move(event));
            };
            for (const auto* type : EventRegistry::instance().types()) {
                if (!type->luaName.empty()) add(describe(*type, type->luaName, type->fields));
            }
            SfmlEventTypes::forEach([&]<typename E>() {
                add(describe(eventType<E>(), core::toSnakeCase(core::typeIdentifier<E>()),
                             core::describeFields<E>(LuaFields::SnakeCase)));
            });
            std::ranges::sort(events, {}, &LuaEvent::luaName); // the same order every run
            return events;
        }

        // pushes the event's fields as a table
        void pushEvent(lua_State* L, const LuaEvent& event, const void* data) {
            lua_createtable(L, 0, static_cast<int>(event.fields.size()));
            for (const auto& [name, access] : event.fields) {
                push_field(L, access, data);
                lua_setfield(L, -2, name.c_str());
            }
        }

        // Calls `callback` with every event of that type. The connection is remembered by
        // the script being run, so F5 can drop it before running the script again.
        boost::signals2::connection listen(EventBus& bus, std::shared_ptr<const LuaEvent> event, sol::protected_function callback) {
            auto connection = bus.subscribe(*event->type, [event, callback = std::move(callback)](const void* data) {
                lua_State* L = callback.lua_state();
                pushEvent(L, *event, data);
                const sol::table table = sol::stack::pop<sol::table>(L);
                (void)checkLuaResult(callback(table), "on_" + event->luaName);
            });
            trackConnection(connection);
            return connection;
        }
    }

    void push_event_table(lua_State* L, const EventType& type, const void* data) {
        lua_createtable(L, 0, static_cast<int>(type.fields.size()));
        for (const auto& field : type.fields) {
            if (field.hidden) continue;
            const auto access = lua_field_access(field);
            if (!access) continue;
            push_field(L, *access, data);
            lua_setfield(L, -2, field.luaName.c_str());
        }
    }

    std::string push_window_event(lua_State* L, const sf::Event& event) {
        std::string name;
        event.visit([&]<typename E>(const E& data) {
            if constexpr (SfmlEventTypes::contains<E>) {
                // described once per kind, as luaEvents describes it for on_<name>
                static const LuaEvent described = describe(eventType<E>(), core::toSnakeCase(core::typeIdentifier<E>()),
                                                           core::describeFields<E>(LuaFields::SnakeCase));
                pushEvent(L, described, &data);
                name = described.luaName;
            }
        });
        return name;
    }

    void lua_event_bind(sol::state& lua) {
        lua.new_usertype<boost::signals2::connection>("EventConnection", sol::no_constructor,
            "connected", &boost::signals2::connection::connected,
            "disconnect", &boost::signals2::connection::disconnect);

        auto bus = lua.new_usertype<EventBus>("EventBus", sol::no_constructor);
        auto names = lua.create_named_table("events");
        std::vector<std::shared_ptr<const LuaEvent>> all;
        for (auto& described : luaEvents()) {
            auto event = std::make_shared<const LuaEvent>(std::move(described));
            // bus:on_<name>(fn) -> the connection
            bus["on_" + event->luaName] = [event](EventBus& self, sol::protected_function callback) {
                return listen(self, event, std::move(callback));
            };
            auto fields = lua.create_table();
            for (const auto& [name, access] : event->fields) fields.add(name);
            names[event->luaName] = fields;
            all.push_back(std::move(event));
        }
        // bus:on(name, fn): the same, by the event's name
        bus["on"] = [all = std::move(all)](EventBus& self, const std::string& name, sol::protected_function callback) {
            const auto found = std::ranges::find(all, name, [](const auto& event) -> const std::string& { return event->luaName; });
            if (found == all.end()) throw std::runtime_error("on: no event '" + name + "' (the events table lists them)");
            return listen(self, *found, std::move(callback));
        };
    }
}
