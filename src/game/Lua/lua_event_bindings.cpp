// lua_event_bind: see lua_game_bindings.h
#include "game/Lua/lua_game_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <optional>
#include <string>
#include <unordered_set>

#include <boost/signals2/connection.hpp>
#include <sol/sol.hpp>

#include "engine/Events/Event.h"
#include "engine/Events/EventBus.h"
#include "engine/Events/EventDispatcher.h"
#include "engine/Core/Log.h"
#include "game/Lua/GameEvents.h"
#include "engine/Scripting/lua_reflection.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaScripts.h"
#include "engine/Core/Reflection.h"
#include "engine/Core/TypeList.h"

namespace ms::lua {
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

        // bus:on_<event_name>(callback) for every event type Lua knows
        template<typename... Events>
        void bind_event_subscribers(sol::usertype<engine::EventBus>& bus, engine::core::TypeList<Events...>) {
            ((bus["on_" + engine::scripting::to_lua_snake_case(engine::core::typeIdentifier<Events>())] = make_event_subscriber<Events>()), ...);
        }

        // what the world's queue carries: the engine's events and the game's
        using QueuedEventTypes = engine::core::ConcatTypeLists<engine::EngineEventTypes, GameEventTypes>;
        // everything game.event_handler can listen to: those and the window's
        using LuaEventTypes = engine::core::ConcatTypeLists<engine::SfmlEventTypes, QueuedEventTypes>;

        // Logs every event type C++ uses (EventRegistry) that Lua can't listen to, so a new
        // event isn't left out of GameEventTypes without anyone noticing.
        void warnAboutUnboundEvents() {
            std::unordered_set<const engine::EventType*> bound;
            LuaEventTypes::forEach([&]<typename T>() { bound.insert(&engine::eventType<T>()); });
            for (const auto* type : engine::EventRegistry::instance().types()) {
                if (!bound.contains(type)) {
                    engine::log::warn("Event {} is used in C++ but Lua can't listen to it: add it to GameEventTypes "
                                      "(game/Lua/GameEvents.h)", type->fullName);
                }
            }
        }
    }

    void lua_event_bind(sol::state& lua) {
        // every queued event type as <Name>Event, and Event with kind() and one accessor per type
        auto gameEvents = lua.create_named_table("events");
        auto eventType = lua.new_usertype<engine::Event>("Event", sol::no_constructor);
        eventType["kind"] = [](const engine::Event& value) { return engine::core::toSnakeCase(value.type().name); };
        QueuedEventTypes::forEach([&]<typename T>() {
            engine::scripting::bind_reflected_event<T>(lua, gameEvents);
            eventType[engine::core::toSnakeCase(engine::core::typeIdentifier<T>())] = [](const engine::Event& value) -> std::optional<T> {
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
                dispatcher.push(engine::Event(combat::HitDetected{first, second}));
            });
        lua.new_usertype<boost::signals2::connection>("EventConnection", sol::no_constructor,
            "connected", &boost::signals2::connection::connected,
            "disconnect", &boost::signals2::connection::disconnect);

        // the Lua name stays EventHandling (game.event_handler) so existing scripts keep working
        auto eventBus = lua.new_usertype<engine::EventBus>("EventHandling", sol::no_constructor);
        bind_event_subscribers(eventBus, LuaEventTypes{});
        warnAboutUnboundEvents();
    }
}
