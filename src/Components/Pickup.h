#ifndef METEORSHIP_PICKUP_H
#define METEORSHIP_PICKUP_H

#include <string>

namespace ms::components {
    // Something lying in space after an enemy dropped it: a spell, or scrap for the shop.
    // Flying over it collects it; scrap also drifts towards a ship close by.
    // It disappears on its own after a while.
    struct Pickup {
        std::string spellId;
        int scrap = 0;         // above 0: scrap worth this much instead of a spell
        float lifeLeft = 15.f; // seconds
        bool taken = false;
    };
}

#endif //METEORSHIP_PICKUP_H
