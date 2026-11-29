//
// Created by iformat on 6/15/26.
//

#ifndef METEORSHIP_EVENT_H
#define METEORSHIP_EVENT_H

#include <type_traits>
#include <utility>
#include <variant>
#include <SFML/System/Vector2.hpp>
#include "ECS/ECS.h"

namespace ms {
    // true when T is one of the variant's alternatives
    template<typename T, typename Variant>
    struct IsVariantAlternative : std::false_type {};
    template<typename T, typename... Alternatives>
    struct IsVariantAlternative<T, std::variant<Alternatives...>>
        : std::bool_constant<(std::is_same_v<T, Alternatives> || ...)> {};

    class Event {
    public:
        struct RemoveEntity {
            ecs::Entity entity;
        };

        struct CollisionDetected {
            ecs::Entity first;
            ecs::Entity second;
            sf::Vector2f normal;
            float penetration;
        };

        struct HitDetected {
            ecs::Entity first;
            ecs::Entity second;
        };

        // any entity with Health reached zero; killer is NullEntity when unknown
        struct EntityDied {
            ecs::Entity entity;
            ecs::Entity killer;
        };

        // the player's health reached zero; the ship is NOT removed, the scene decides
        struct PlayerDied {
            ecs::Entity entity;
        };

        using events_t = std::variant<RemoveEntity, CollisionDetected, HitDetected, EntityDied, PlayerDied>;
        events_t event_data;

        // only the event types listed in events_t (L10)
        template<typename T>
            requires IsVariantAlternative<std::remove_cvref_t<T>, events_t>::value
        constexpr Event(T&& data) : event_data(std::forward<T>(data)) {}

        template <typename Visitor>
        decltype(auto) visit(Visitor&& visitor) const {
            return std::visit(std::forward<Visitor>(visitor), event_data);
        }
    };
}

#endif //METEORSHIP_EVENT_H
