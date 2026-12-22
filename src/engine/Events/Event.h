#ifndef METEORSHIP_EVENT_H
#define METEORSHIP_EVENT_H

// Events: plain structs raised during a simulation step, queued in the world's
// EventDispatcher and handed to the EventBus when the step ends. Any small struct that
// can be copied byte for byte is an event (GameEvent below); nothing lists them. The
// engine's own are nested in Event (Event::RemoveEntity, Event::CollisionDetected); a
// game declares its own next to the code that raises them (MeteorShip: combat::EntityDied,
// run::WaveStarted...).
//
// Every event type gets an EventType the first time C++ names it (eventType<E>()), and
// that happens before main runs, so EventRegistry lists every event the program can raise
// or listen to. An event marked MS_EVENT (engine/Events/EventMark.h) is described with its
// fields, and Lua can listen to it (engine/Scripting/lua_event_bindings.h).

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <vector>

// Clang (and so CLion's clangd) can't parse reflection yet; the game is built by GCC
#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Core/FieldInfo.h"
#include "engine/Core/Reflection.h"
#include "engine/Core/TypeList.h"
#include "engine/Events/EventMark.h"

namespace ms::engine {
    // how big an event may be; it travels by value through the world's queue
    inline constexpr std::size_t MaxEventSize = 48;

    // A struct that can be an event: copied byte for byte, small enough for the queue.
    template<typename E>
    concept GameEvent = std::is_class_v<E> && std::is_trivially_copyable_v<E> && sizeof(E) <= MaxEventSize &&
                        alignof(E) <= alignof(std::max_align_t);

    // What the program knows of one event type.
    struct EventType {
        std::size_t id = 0;         // small, dense: an index for the bus's listeners
        std::string_view name;      // as written: "WaveStarted"
        std::string_view fullName;  // "ms::run::WaveStarted"
        // a marked event (MS_EVENT): on_<luaName> in Lua ("wave_started"), and its fields;
        // empty for one Lua doesn't see
        std::string luaName;
        std::vector<core::FieldInfo> fields;
        // the mark's .effects: what a game plays when it is raised (World::raise)
        std::string effects;
    };

    class EventRegistry {
        std::vector<const EventType*> all;

    public:
        static EventRegistry& instance() {
            static EventRegistry registry;
            return registry;
        }

        const EventType& add(const EventType& type) {
            all.push_back(&type);
            return type;
        }

        // every event type C++ names, in no particular order
        [[nodiscard]] const std::vector<const EventType*>& types() const { return all; }

        // the event Lua knows by that name ("wave_started"); nullptr when there is none
        [[nodiscard]] const EventType* find(const std::string_view luaName) const {
            const auto found = std::ranges::find_if(all, [luaName](const EventType* type) {
                return !luaName.empty() && type->luaName == luaName;
            });
            return found == all.end() ? nullptr : *found;
        }
    };

    namespace detail {
        inline std::size_t nextEventId() {
            static std::size_t next = 0;
            return next++;
        }

#if defined(__cpp_impl_reflection)
        template<typename E>
        consteval bool isMarkedEvent() {
            return !std::meta::annotations_of_with_type(^^E, ^^EventMark).empty();
        }

        template<typename E>
        consteval EventMark eventMarkOf() {
            return std::meta::extract<EventMark>(std::meta::annotations_of_with_type(^^E, ^^EventMark)[0]);
        }
#endif

        template<typename E>
        const EventType& describeEvent() {
            static const EventType type = [] {
                EventType made{
                    .id = nextEventId(),
                    .name = core::typeIdentifier<E>(),
#if defined(__cpp_impl_reflection)
                    .fullName = std::meta::display_string_of(^^E),
#else
                    .fullName = typeid(E).name(),
#endif
                };
#if defined(__cpp_impl_reflection)
                if constexpr (isMarkedEvent<E>()) {
                    constexpr EventMark mark = eventMarkOf<E>();
                    made.luaName = mark.lua_name.empty() ? core::toSnakeCase(made.name) : std::string(mark.lua_name.view());
                    made.fields = core::describeFields<E>(scripting::LuaFields::SnakeCase);
                    made.effects = std::string(mark.effects.view());
                }
#endif
                return made;
            }();
            return type;
        }

        // set before main runs for every event type C++ names
        template<typename E>
        inline const EventType* const registeredEvent = &EventRegistry::instance().add(describeEvent<E>());
    }

    // The event type of E, described the first time it is asked for.
    template<GameEvent E>
    [[nodiscard]] const EventType& eventType() {
        (void)detail::registeredEvent<E>; // so it is in the registry before main
        return detail::describeEvent<E>();
    }

    // One event of any type, as the world's queue keeps it: which type, and a copy of it.
    class Event {
    public:
        // ---- the engine's own events ----

        // the world removes the entity when its queued events are handed out (World::queueRemoval)
        struct MS_EVENT RemoveEntity {
            ecs::Entity entity;
        };

        // two collision shapes overlap; what to do about it is the game's. Not queued:
        // CollisionSystem hands it straight to its resolver, so nothing listens for it
        struct CollisionDetected {
            ecs::Entity first;
            ecs::Entity second;
            sf::Vector2f normal;
            float penetration;
        };

        // any event; a copy of it is kept
        template<GameEvent E>
            requires(!std::is_same_v<std::remove_cvref_t<E>, Event>)
        Event(const E& data) : kind(&eventType<E>()) { // NOLINT(google-explicit-constructor): events convert
            std::memcpy(storage, &data, sizeof(E));
        }

        [[nodiscard]] const EventType& type() const { return *kind; }

        template<GameEvent E>
        [[nodiscard]] bool is() const { return kind == &eventType<E>(); }

        // the event as E, or nullptr when it is another kind
        template<GameEvent E>
        [[nodiscard]] const E* getIf() const {
            return is<E>() ? std::launder(reinterpret_cast<const E*>(storage)) : nullptr;
        }

        // the event's bytes, for code that has its type only at run time (the bus)
        [[nodiscard]] const void* data() const { return storage; }

    private:
        const EventType* kind;
        alignas(std::max_align_t) std::byte storage[MaxEventSize]{};
    };
}

#endif //METEORSHIP_EVENT_H
