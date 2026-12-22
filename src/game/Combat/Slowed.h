#ifndef METEORSHIP_SLOWED_H
#define METEORSHIP_SLOWED_H

// Slowed: everything it does goes slower for a while (engine/ECS/Pace.h): it moves, turns and
// reloads at that much less than its pace, and frozen, slowed by all of it, it does nothing at all.
// Anything that moves can be, a ship or a shot (slowDown; Lua: ecs:slow). SlowSystem counts it
// down. While it lasts it is drawn in blue (Drawing/DrawingSystem.h).

#include <vector>

#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/Entity.h"

namespace ms::combat {
    struct MS_COMPONENT Slowed {
        struct Slow {
            float amount = 0.f;
            float timeLeft = 0.f; // s
        };
        // those on it now; none is both weaker and shorter than another
        MS_LUA_HIDDEN std::vector<Slow> slows;
        // The strongest of them, which is the one that counts: 0.4 is 40% slower, 1 is frozen.
        float amount = 0.f;

        [[nodiscard]] bool isFrozen() const { return amount >= 1.f; }
    };

    // Slows it by that share (0 to 1) for that long, as far as its "resistances" let it ("slow").
    // Slows don't add up: the strongest there is counts, and when it ends the next one. False when
    // nothing comes of it: it is dead or gone, doesn't move, or is immune, or there is nothing in it.
    bool slowDown(engine::ecs::ECS& ecs, engine::ecs::Entity target, float amount, float seconds);

    // Works out its Pace from what slows it now, and takes both away when nothing does any more
    // (for SlowSystem, once some of it is over).
    void settlePace(engine::ecs::ECS& ecs, engine::ecs::Entity entity);
}

#endif //METEORSHIP_SLOWED_H
