#ifndef METEORSHIP_BURNING_H
#define METEORSHIP_BURNING_H

// On fire: a hit of fire damage every half second until it burns out. Anything with Health can
// burn (setOnFire; Lua: ecs:burn). BurningSystem deals the hits through dealDamage, so the ship's
// damage and what burns' resistance to fire count, and whoever set it on fire is credited. They
// show the "burn" effects instead of "hit".

#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/Entity.h"

namespace ms::combat {
    struct MS_COMPONENT Burning {
        static constexpr float HitEvery = 0.5f; // s

        float perSecond = 0.f; // damage
        int hitsLeft = 0;
        float untilNext = HitEvery; // s to the next hit
        engine::ecs::Entity source = engine::ecs::NullEntity; // who set it on fire
    };

    // Sets it on fire for that long. Two fires don't add up: what burns already burns on at the
    // higher damage, for the longer time. False when it can't burn: it is dead or gone, has no
    // Health, or there is no damage or time in it.
    bool setOnFire(engine::ecs::ECS& ecs, engine::ecs::Entity target, float perSecond, float seconds,
                   engine::ecs::Entity source = engine::ecs::NullEntity);
}

#endif //METEORSHIP_BURNING_H
