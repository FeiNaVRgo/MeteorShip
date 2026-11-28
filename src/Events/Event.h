//
// Created by iformat on 6/15/26.
//

#ifndef METEORSHIP_EVENT_H
#define METEORSHIP_EVENT_H

#include <variant>
#include <SFML/System/Vector2.hpp>
#include "ECS/ECS.h"

namespace ms {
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

        template<typename TEventSubVariant> //I probably should check if the data type is in variant
        constexpr Event(TEventSubVariant data) : event_data(data) {}

        template <typename Visitor>
        decltype(auto) visit(Visitor&& visitor) const {
            return std::visit(std::forward<Visitor>(visitor), event_data);
        }
    };
}

#endif //METEORSHIP_EVENT_H
