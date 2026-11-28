#ifndef METEORSHIP_HITRESPONSESYSTEM_H
#define METEORSHIP_HITRESPONSESYSTEM_H

#include <cstdint>
#include <unordered_set>

#include <boost/signals2/connection.hpp>

#include "ECS/ECS.h"
#include "Events/Event.h"

namespace ms {
    class World;
}

namespace ms::utility {
    class EventHandling;
}

namespace ms::systems {
    class HitResponseSystem : public ecs::System {
        boost::signals2::scoped_connection hitDetectedConnection;

    public:
        explicit HitResponseSystem(utility::EventHandling& eventHandler);

        void update(float deltaTime) override;
        void reset() override;

    private:
        // entity pairs that touched in the previous / current step
        std::unordered_set<std::uint64_t> previousContacts;
        std::unordered_set<std::uint64_t> currentContacts;

        static std::uint64_t pairKey(ecs::Entity first, ecs::Entity second);

        // speed (px/s) added to the ship, away from an enemy that touches it
        static constexpr float ContactKnockback = 220.f;
        static void applyContactDamage(World& world, ecs::Entity player, ecs::Entity enemy, float damage);

        void handleHitDetected(const Event::HitDetected& event);
    };
}

#endif //METEORSHIP_HITRESPONSESYSTEM_H
