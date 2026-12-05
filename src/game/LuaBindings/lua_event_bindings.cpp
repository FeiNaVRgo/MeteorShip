// lua_event_bind: see lua_game_bindings.h
#include "game/LuaBindings/lua_game_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <optional>
#include <string>

#include <boost/signals2/connection.hpp>
#include <sol/sol.hpp>

#include "engine/Events/Event.h"
#include "engine/Events/EventBus.h"
#include "engine/Events/EventDispatcher.h"
#include "engine/LuaBindings/lua_reflection.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaScripts.h"
#include "engine/Utility/Reflection.h"
#include "engine/Utility/TypeList.h"

namespace ms::scripting {
    namespace {
        template<typename T>
        auto make_event_subscriber() {
            return [](engine::EventBus& bus, sol::protected_function callback) {
                auto connection = bus.subscribe<T>([callback = std::move(callback)](const T& event) mutable {
                    const T eventCopy = event;
                    (void)engine::scripting::checkLuaResult(callback(eventCopy), "event callback");
                });
                // remembered by the script being run, so F5 can drop it before running the script again
                engine::scripting::trackConnection(connection);
                return connection;
            };
        }

        // bus:on_<event_name>(callback) for every event type the bus carries
        template<typename... Events>
        void bind_event_subscribers(sol::usertype<engine::EventBus>& bus, engine::utility::TypeList<Events...>) {
            ((bus["on_" + engine::scripting::to_lua_snake_case(engine::utility::typeIdentifier<Events>())] = make_event_subscriber<Events>()), ...);
        }
    }

    void lua_event_bind(sol::state& lua) {
        // every game event type as <Name>Event, and Event with kind() and one accessor per type
        auto gameEvents = lua.create_named_table("events");
        auto eventType = lua.new_usertype<engine::Event>("Event", sol::no_constructor);
        eventType["kind"] = [](const engine::Event& value) {
            return value.visit([]<typename T>(const T&) { return engine::utility::toSnakeCase(engine::utility::typeIdentifier<T>()); });
        };
        engine::Event::Types::forEach([&]<typename T>() {
            engine::scripting::bind_reflected_event<T>(lua, gameEvents);
            eventType[engine::utility::toSnakeCase(engine::utility::typeIdentifier<T>())] = [](const engine::Event& value) -> std::optional<T> {
                if (const auto* event = value.getIf<T>()) return *event;
                return std::nullopt;
            };
        });
        gameEvents["Event"] = lua.get<sol::object>("Event");
        lua.new_usertype<engine::EventDispatcher>("EventDispatcher", sol::no_constructor,
            "empty", &engine::EventDispatcher::empty,
            "poll", &engine::EventDispatcher::poll,
            "push_remove_entity", [](engine::EventDispatcher& dispatcher, engine::ecs::Entity entity) {
                dispatcher.push(engine::Event(engine::Event::RemoveEntity{entity}));
            },
            "push_collision_detected", [](engine::EventDispatcher& dispatcher, engine::ecs::Entity first,
                                           engine::ecs::Entity second, const sf::Vector2f& normal, float penetration) {
                dispatcher.push(engine::Event(engine::Event::CollisionDetected{first, second, normal, penetration}));
            },
            "push_hit_detected", [](engine::EventDispatcher& dispatcher, engine::ecs::Entity first, engine::ecs::Entity second) {
                dispatcher.push(engine::Event(engine::Event::HitDetected{first, second}));
            });
        lua.new_usertype<boost::signals2::connection>("EventConnection", sol::no_constructor,
            "connected", &boost::signals2::connection::connected,
            "disconnect", &boost::signals2::connection::disconnect);

        // the Lua name stays EventHandling (game.event_handler) so existing scripts keep working
        auto eventBus = lua.new_usertype<engine::EventBus>("EventHandling", sol::no_constructor);
        bind_event_subscribers(eventBus, engine::AllEventTypes{});
    }
}
