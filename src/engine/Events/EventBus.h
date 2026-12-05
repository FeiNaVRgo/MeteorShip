#ifndef METEORSHIP_EVENTBUS_H
#define METEORSHIP_EVENTBUS_H

// Subscribe to an event type, publish events of it. Every event type has its own
// typed signal, made at compile time from a TypeList, so subscribing to a type the
// bus doesn't carry is a compile error and nothing is cast through void*.
//
//   auto connection = bus.subscribe<sf::Event::KeyPressed>([](const sf::Event::KeyPressed& key) { ... });
//   bus.publish(Event::PlayerDied{player});

#include <concepts>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

#include <boost/signals2/connection.hpp>
#include <boost/signals2/signal.hpp>
#include <SFML/Window/Event.hpp>

#include "engine/Events/Event.h"
#include "engine/Utility/TypeList.h"

namespace ms::engine {
    // the SFML window events games can subscribe to
    using SfmlEventTypes = utility::TypeList<
        sf::Event::Closed, sf::Event::Resized, sf::Event::FocusLost, sf::Event::FocusGained,
        sf::Event::TextEntered, sf::Event::KeyPressed, sf::Event::KeyReleased, sf::Event::MouseWheelScrolled,
        sf::Event::MouseButtonPressed, sf::Event::MouseButtonReleased, sf::Event::MouseMoved,
        sf::Event::MouseMovedRaw, sf::Event::MouseEntered, sf::Event::MouseLeft,
        sf::Event::JoystickButtonPressed, sf::Event::JoystickButtonReleased, sf::Event::JoystickMoved,
        sf::Event::JoystickConnected, sf::Event::JoystickDisconnected, sf::Event::TouchBegan,
        sf::Event::TouchMoved, sf::Event::TouchEnded, sf::Event::SensorChanged>;

    // everything the game's bus carries: window events, then game events
    using AllEventTypes = utility::ConcatTypeLists<SfmlEventTypes, Event::Types>;

    template<typename List>
    class BasicEventBus;

    template<typename... Events>
    class BasicEventBus<utility::TypeList<Events...>> {
        template<typename E>
        using Signal = boost::signals2::signal<void(const E&)>;

        std::tuple<Signal<Events>...> signals;

    public:
        using Types = utility::TypeList<Events...>;

        template<typename E>
        static constexpr bool carries = Types::template contains<E>;

        // Calls handler with every event of type E until the connection is dropped.
        template<typename E, typename Handler>
            requires carries<E> && std::invocable<Handler&, const E&>
        boost::signals2::connection subscribe(Handler&& handler) {
            return std::get<Signal<E>>(signals).connect(std::forward<Handler>(handler));
        }

        template<typename E>
            requires carries<std::remove_cvref_t<E>>
        void publish(const E& event) {
            std::get<Signal<std::remove_cvref_t<E>>>(signals)(event);
        }

        // a queued game event: published as whatever it holds
        void publish(const Event& event) {
            event.visit([this](const auto& data) { publish(data); });
        }

        // a window event; kinds the bus doesn't carry are ignored
        void publish(const sf::Event& event) {
            event.visit([this]<typename E>(const E& data) {
                if constexpr (carries<E>) publish(data);
            });
        }

        template<typename E>
        void publish(const std::optional<E>& event) {
            if (event) publish(*event);
        }
    };

    using EventBus = BasicEventBus<AllEventTypes>;
}

#endif //METEORSHIP_EVENTBUS_H
