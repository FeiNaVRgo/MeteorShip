// lua_event_bind: see lua_game_bindings.h
#include "LuaBindings/lua_game_bindings.h"
#include "LuaBindings/sol_optional_compat.h"

#include <optional>
#include <string>

#include <boost/signals2/connection.hpp>
#include <sol/sol.hpp>

#include "Events/Event.h"
#include "Events/EventBus.h"
#include "Events/EventDispatcher.h"
#include "LuaBindings/lua_reflection.h"
#include "Scripting/LuaCall.h"
#include "Scripting/LuaScripts.h"
#include "Utility/Reflection.h"
#include "Utility/TypeList.h"

namespace ms::scripting {
    namespace {
        template<typename T>
        auto make_event_subscriber() {
            return [](EventBus& bus, sol::protected_function callback) {
                auto connection = bus.subscribe<T>([callback = std::move(callback)](const T& event) mutable {
                    const T eventCopy = event;
                    (void)checkLuaResult(callback(eventCopy), "event callback");
                });
                // remembered by the script being run, so F5 can drop it before running the script again
                trackConnection(connection);
                return connection;
            };
        }

        // bus:on_<event_name>(callback) for every event type the bus carries
        template<typename... Events>
        void bind_event_subscribers(sol::usertype<EventBus>& bus, utility::TypeList<Events...>) {
            ((bus["on_" + to_lua_snake_case(utility::typeIdentifier<Events>())] = make_event_subscriber<Events>()), ...);
        }
    }

    void lua_event_bind(sol::state& lua) {
        // every game event type as <Name>Event, and Event with kind() and one accessor per type
        auto gameEvents = lua.create_named_table("events");
        auto eventType = lua.new_usertype<Event>("Event", sol::no_constructor);
        eventType["kind"] = [](const Event& value) {
            return value.visit([]<typename T>(const T&) { return utility::toSnakeCase(utility::typeIdentifier<T>()); });
        };
        Event::Types::forEach([&]<typename T>() {
            bind_reflected_event<T>(lua, gameEvents);
            eventType[utility::toSnakeCase(utility::typeIdentifier<T>())] = [](const Event& value) -> std::optional<T> {
                if (const auto* event = value.getIf<T>()) return *event;
                return std::nullopt;
            };
        });
        gameEvents["Event"] = lua.get<sol::object>("Event");
        lua.new_usertype<EventDispatcher>("EventDispatcher", sol::no_constructor,
            "empty", &EventDispatcher::empty,
            "poll", &EventDispatcher::poll,
            "push_remove_entity", [](EventDispatcher& dispatcher, ecs::Entity entity) {
                dispatcher.push(Event(Event::RemoveEntity{entity}));
            },
            "push_collision_detected", [](EventDispatcher& dispatcher, ecs::Entity first,
                                           ecs::Entity second, const sf::Vector2f& normal, float penetration) {
                dispatcher.push(Event(Event::CollisionDetected{first, second, normal, penetration}));
            },
            "push_hit_detected", [](EventDispatcher& dispatcher, ecs::Entity first, ecs::Entity second) {
                dispatcher.push(Event(Event::HitDetected{first, second}));
            });
        lua.new_usertype<boost::signals2::connection>("EventConnection", sol::no_constructor,
            "connected", &boost::signals2::connection::connected,
            "disconnect", &boost::signals2::connection::disconnect);

        // the Lua name stays EventHandling (game.event_handler) so existing scripts keep working
        auto eventBus = lua.new_usertype<EventBus>("EventHandling", sol::no_constructor);
        bind_event_subscribers(eventBus, AllEventTypes{});
    }
}
