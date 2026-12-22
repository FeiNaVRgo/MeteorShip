#ifndef METEORSHIP_TRAITSYSTEM_H
#define METEORSHIP_TRAITSYSTEM_H

#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "game/Combat/Queries.h"
#include "game/Ship/Traits.h"

namespace ms::ship {
    // Runs the ship's on_update hooks every step, its pilot's first: auras, and what happens every
    // so often. A destroyed ship's don't run.
    class TraitSystem : public engine::ecs::System {
        std::vector<engine::ecs::Entity> ships;

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            ships.clear();
            ecs.view<Traits>().each([&](const engine::ecs::Entity ship, const Traits&) {
                if (!combat::isDead(ecs, ship)) ships.push_back(ship);
            });
            // after the view, because hooks run Lua, which may add entities
            for (const auto ship : ships) updateTraits(world, ship, deltaTime);
        }

        void reset() override { ships.clear(); }
    };
}

#endif //METEORSHIP_TRAITSYSTEM_H
