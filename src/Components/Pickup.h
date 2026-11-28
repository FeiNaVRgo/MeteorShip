#ifndef METEORSHIP_PICKUP_H
#define METEORSHIP_PICKUP_H

#include <string>

namespace ms::components {
    // A spell lying in space after an enemy dropped it. Flying over it adds the spell
    // to the inventory; it disappears on its own after a while.
    struct Pickup {
        std::string spellId;
        float lifeLeft = 15.f; // seconds
        bool taken = false;
    };
}

#endif //METEORSHIP_PICKUP_H
