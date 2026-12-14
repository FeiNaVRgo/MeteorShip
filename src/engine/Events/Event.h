#ifndef METEORSHIP_EVENT_H
#define METEORSHIP_EVENT_H

// Game events: raised during a simulation step, queued in the world's EventDispatcher
// and handed to the EventBus when the step ends. Adding an event type is one entry in
// Event::Types; the bus, the dispatcher and the Lua bindings all follow that list.

#include <type_traits>
#include <utility>
#include <variant>

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Core/TypeList.h"

namespace ms::engine {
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

        // damage landed on an entity (MeteorShip's combat::dealDamage: shots, explosions, ramming,
        // Lua's ecs:damage); source is who is credited, NullEntity when nobody
        struct EntityDamaged {
            ecs::Entity entity;
            ecs::Entity source;
            float amount;
            bool critical;
        };

        // an enemy was made (by a wave or Lua's world:spawn_enemy), after its on_spawn
        struct EnemySpawned {
            ecs::Entity entity;
        };

        // a wave began (the first is 1)
        struct WaveStarted {
            int wave;
        };

        using Types = core::TypeList<RemoveEntity, CollisionDetected, HitDetected, EntityDied, PlayerDied,
                                        EntityDamaged, EnemySpawned, WaveStarted>;
        using events_t = Types::apply<std::variant>;
        events_t event_data;

        // only the event types listed in Types (L10)
        template<typename T>
            requires Types::contains<std::remove_cvref_t<T>>
        constexpr Event(T&& data) : event_data(std::forward<T>(data)) {}

        template<typename Visitor>
        decltype(auto) visit(Visitor&& visitor) const {
            return std::visit(std::forward<Visitor>(visitor), event_data);
        }

        // the event as T, or nullptr when it is another kind
        template<typename T>
            requires Types::contains<T>
        [[nodiscard]] const T* getIf() const {
            return std::get_if<T>(&event_data);
        }
    };
}

#endif //METEORSHIP_EVENT_H
