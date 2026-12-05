#ifndef METEORSHIP_ACTIONEFFECTS_H
#define METEORSHIP_ACTIONEFFECTS_H

#include <memory>

#include "game/Content/ActionTable.h"

namespace ms::components {
    // The "effects" of the definition this entity came from (an enemy, the ship, a
    // spell's projectile). Its lists replace the defaults from actions.json.
    struct ActionEffects {
        std::shared_ptr<const content::ActionTable> table;
    };
}

#endif //METEORSHIP_ACTIONEFFECTS_H
