#ifndef METEORSHIP_PILOTSTATS_H
#define METEORSHIP_PILOTSTATS_H

#include "engine/ECS/ComponentMark.h"

// What the pilot flying the ship is better or worse at during the run, as multipliers
// (1 = like everyone else). Set from the pilot's `stats` when the run starts
// (Pilots/Pilots.h); Lua may change them any time (ecs:get_pilot_stats), so an
// ability can double the fire rate for a while. They are the pilot's part only: what its
// items add comes on top when a stat is asked for (ship::statsOf, Ship/Traits.h). Hull, speed,
// handling and pickup range are stats too, but those are in what the ship is made of.

namespace ms::pilots {
    // A saved run keeps them as they were (an ability running may have changed them; its
    // end call still comes, since the abilities' time left is kept too).
    struct MS_COMPONENT_WITH(.save = true) PilotStats {
        float damage = 1.f;       // what the ship's shots, blasts and ramming deal
        float fireRate = 1.f;     // how fast its turrets' cast delay and recharge run out
        float manaRecharge = 1.f; // how fast its turrets' mana fills up
        float scrapGain = 1.f;    // scrap it gets for every piece it picks up
    };
}

#endif //METEORSHIP_PILOTSTATS_H
