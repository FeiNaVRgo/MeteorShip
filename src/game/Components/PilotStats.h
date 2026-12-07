#ifndef METEORSHIP_PILOTSTATS_H
#define METEORSHIP_PILOTSTATS_H

// What the pilot flying the ship is better or worse at during the run, as multipliers
// (1 = like everyone else). Set from the pilot's `stats` when the run starts
// (Scripting/Pilots.h); Lua may change them any time (ecs:get_pilot_stats), so an
// ability can double the fire rate for a while. Hull, speed, handling and pickup range
// are stats too, but they are applied to the ship once, when it is made.

namespace ms::components {
    struct PilotStats {
        float damage = 1.f;       // what the ship's shots, blasts and ramming deal
        float fireRate = 1.f;     // how fast its turrets' cast delay and recharge run out
        float manaRecharge = 1.f; // how fast its turrets' mana fills up
        float scrapGain = 1.f;    // scrap it gets for every piece it picks up
    };
}

#endif //METEORSHIP_PILOTSTATS_H
