#ifndef METEORSHIP_HITRESPONSESYSTEM_H
#define METEORSHIP_HITRESPONSESYSTEM_H

#include <cstdint>
#include <unordered_set>

#include <boost/signals2/connection.hpp>

#include "engine/ECS/Entity.h"
#include "game/Combat/CombatEvents.h"
#include "engine/ECS/System.h"
#include "engine/Events/Event.h"
#include "engine/Events/EventBus.h"

namespace ms::engine {
    class World;
}
namespace ms::combat {
    // What a HitDetected means: an enemy touching the player hurts it and knocks it
    // back; a projectile hitting something deals damage, explodes, releases a collision
    // trigger's payload, runs its hooks and (unless it pierces) dies. A piercing shot
    // goes on hurting a target and releasing its payload every step it is inside it.
    class HitResponseSystem : public engine::ecs::System {
        boost::signals2::scoped_connection hitDetectedConnection;
        // entity pairs that touched in the previous / current step
        std::unordered_set<std::uint64_t> previousContacts;
        std::unordered_set<std::uint64_t> currentContacts;

        // speed (px/s) added to the ship, away from an enemy that touches it
        static constexpr float ContactKnockback = 220.f;
        static void applyContactDamage(engine::World& world, engine::ecs::Entity player, engine::ecs::Entity enemy, float damage);

        void handleHitDetected(const combat::HitDetected& event);

    public:
        explicit HitResponseSystem(engine::EventBus& events);

        void update(float deltaTime) override;
        void reset() override;
    };
}

#endif //METEORSHIP_HITRESPONSESYSTEM_H
