#ifndef METEORSHIP_SYSTEM_H
#define METEORSHIP_SYSTEM_H

#include <cassert>

namespace ms::engine {
    class World;
}

namespace ms::engine::ecs {
    template<typename Components, typename Entities>
    class BasicECS; // ECS.h; the defaults are given there

    // A step of the simulation. Systems run in the order they were registered.
    class System {
        World* world = nullptr;

        template<typename, typename>
        friend class BasicECS;

    public:
        virtual ~System() = default;

        [[nodiscard]] World& getWorld() const {
            assert(world != nullptr);
            return *world;
        }

        virtual void update(float) {}
        virtual void render() {}
        // drop any cached state (entity IDs, timers); called when the world is cleared
        virtual void reset() {}
    };
}

#endif //METEORSHIP_SYSTEM_H
