#ifndef METEORSHIP_EVENTBUS_H
#define METEORSHIP_EVENTBUS_H

// Subscribe to an event type, publish events of it. Any event type (engine/Events/Event.h:
// the engine's, the game's, SFML's window events) gets its own signal the first time it is
// subscribed to, kept by its EventType's id, so the bus needs no list of the types it
// carries. C++ subscribes by type and gets the event as itself; code that only has the
// EventType (Lua's on_<name>) subscribes with it and gets the event's bytes.
//
//   auto connection = bus.subscribe<sf::Event::KeyPressed>([](const sf::Event::KeyPressed& key) { ... });
//   bus.publish(run::WaveStarted{3});

#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <boost/signals2/signal.hpp>
#include <SFML/Window/Event.hpp>

#include "engine/Events/Event.h"
#include "engine/Core/TypeList.h"

namespace ms::engine {
    // the SFML window events games can subscribe to
    using SfmlEventTypes = core::TypeList<
        sf::Event::Closed, sf::Event::Resized, sf::Event::FocusLost, sf::Event::FocusGained,
        sf::Event::TextEntered, sf::Event::KeyPressed, sf::Event::KeyReleased, sf::Event::MouseWheelScrolled,
        sf::Event::MouseButtonPressed, sf::Event::MouseButtonReleased, sf::Event::MouseMoved,
        sf::Event::MouseMovedRaw, sf::Event::MouseEntered, sf::Event::MouseLeft,
        sf::Event::JoystickButtonPressed, sf::Event::JoystickButtonReleased, sf::Event::JoystickMoved,
        sf::Event::JoystickConnected, sf::Event::JoystickDisconnected, sf::Event::TouchBegan,
        sf::Event::TouchMoved, sf::Event::TouchEnded, sf::Event::SensorChanged>;

    class EventBus {
        // one event type's listeners, each handed the event's bytes
        using Signal = boost::signals2::signal<void(const void*)>;

        std::vector<std::unique_ptr<Signal>> channels; // by EventType::id; null where nobody listens
        // listeners to every event, told its type too (null while there are none)
        using AnySignal = boost::signals2::signal<void(const EventType&, const void*)>;
        std::unique_ptr<AnySignal> any;

        [[nodiscard]] Signal* find(const EventType& type) const {
            return type.id < channels.size() ? channels[type.id].get() : nullptr;
        }

        Signal& channel(const EventType& type) {
            if (channels.size() <= type.id) channels.resize(type.id + 1);
            auto& slot = channels[type.id];
            if (!slot) slot = std::make_unique<Signal>();
            return *slot;
        }

    public:
        // Calls handler with every event of type E until the connection is dropped.
        template<GameEvent E, typename Handler>
            requires std::invocable<Handler&, const E&>
        boost::signals2::connection subscribe(Handler&& handler) {
            return channel(eventType<E>()).connect([handler = std::forward<Handler>(handler)](const void* event) mutable {
                handler(*static_cast<const E*>(event));
            });
        }

        // Calls handler with the bytes of every event of that type (it knows the type
        // from the EventType: its fields, engine/Core/FieldInfo.h).
        boost::signals2::connection subscribe(const EventType& type, std::function<void(const void*)> handler) {
            return channel(type).connect(std::move(handler));
        }

        // Calls handler with every event published, whatever its type (a game's effects,
        // which go by what the EventType says).
        boost::signals2::connection subscribeAll(std::function<void(const EventType&, const void*)> handler) {
            if (!any) any = std::make_unique<AnySignal>();
            return any->connect(std::move(handler));
        }

        template<GameEvent E>
        void publish(const E& event) {
            const auto& type = eventType<E>();
            if (auto* listeners = find(type)) (*listeners)(&event);
            if (any) (*any)(type, &event);
        }

        // a queued event: published as whatever it holds
        void publish(const Event& event) {
            if (auto* listeners = find(event.type())) (*listeners)(event.data());
            if (any) (*any)(event.type(), event.data());
        }

        // a window event; kinds outside SfmlEventTypes are ignored
        void publish(const sf::Event& event) {
            event.visit([this]<typename E>(const E& data) {
                if constexpr (SfmlEventTypes::contains<E>) publish(data);
            });
        }

        template<typename E>
        void publish(const std::optional<E>& event) {
            if (event) publish(*event);
        }
    };
}

#endif //METEORSHIP_EVENTBUS_H
