#ifndef METEORSHIP_EVENTDISPATCHER_H
#define METEORSHIP_EVENTDISPATCHER_H

// The world's queue of game events raised during a step; the scene drains it into
// the EventBus at safe points (drainInto), so handlers never run inside a system.

#include <optional>
#include <queue>
#include <utility>

#include "engine/Events/Event.h"

namespace ms::engine {
    class EventDispatcher {
        std::queue<Event> events;

    public:
        [[nodiscard]] std::optional<Event> poll() {
            if (events.empty()) return std::nullopt;
            auto event = std::move(events.front());
            events.pop();
            return event;
        }

        void push(Event event) { events.push(std::move(event)); }

        // hands every queued event to bus.publish, including ones handlers queue meanwhile
        template<typename Bus>
        void drainInto(Bus& bus) {
            while (auto event = poll()) bus.publish(*event);
        }

        void clear() { events = {}; }

        [[nodiscard]] bool empty() const { return events.empty(); }
    };
}

#endif //METEORSHIP_EVENTDISPATCHER_H
