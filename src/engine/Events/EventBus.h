#ifndef METEORSHIP_EVENTBUS_H
#define METEORSHIP_EVENTBUS_H

// Subscribe to an event type, publish events of it. Any event type (engine/Events/Event.h:
// the engine's, the game's, SFML's window events) gets its own typed signal the first time
// it is subscribed to, kept by its EventType's id, so nothing is cast through void* by
// the caller and the bus needs no list of the types it carries.
//
//   auto connection = bus.subscribe<sf::Event::KeyPressed>([](const sf::Event::KeyPressed& key) { ... });
//   bus.publish(run::WaveStarted{3});

#include <concepts>
#include <cstddef>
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
        // one event type's listeners
        struct Channel {
            virtual ~Channel() = default;
            virtual void emit(const void* event) = 0;
        };

        template<typename E>
        struct TypedChannel final : Channel {
            boost::signals2::signal<void(const E&)> signal;
            void emit(const void* event) override { signal(*static_cast<const E*>(event)); }
        };

        std::vector<std::unique_ptr<Channel>> channels; // by EventType::id; null where nobody listens

        [[nodiscard]] Channel* find(const EventType& type) const {
            return type.id < channels.size() ? channels[type.id].get() : nullptr;
        }

        template<typename E>
        TypedChannel<E>& channel() {
            const auto& type = eventType<E>();
            if (channels.size() <= type.id) channels.resize(type.id + 1);
            auto& slot = channels[type.id];
            if (!slot) slot = std::make_unique<TypedChannel<E>>();
            return static_cast<TypedChannel<E>&>(*slot);
        }

    public:
        // Calls handler with every event of type E until the connection is dropped.
        template<GameEvent E, typename Handler>
            requires std::invocable<Handler&, const E&>
        boost::signals2::connection subscribe(Handler&& handler) {
            return channel<E>().signal.connect(std::forward<Handler>(handler));
        }

        template<GameEvent E>
        void publish(const E& event) {
            if (auto* listeners = find(eventType<E>())) listeners->emit(&event);
        }

        // a queued event: published as whatever it holds
        void publish(const Event& event) {
            if (auto* listeners = find(event.type())) listeners->emit(event.data());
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
