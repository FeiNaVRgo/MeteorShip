#ifndef METEORSHIP_IMMOVABLE_H
#define METEORSHIP_IMMOVABLE_H

#include "engine/ECS/ComponentMark.h"

namespace ms::engine::physics {
    // Moves for nobody when things collide: whatever bumps into it gives way, the ship
    // too (a rock, a station's wall). Two immovable things push each other apart.
    struct MS_COMPONENT Immovable {};
}

#endif //METEORSHIP_IMMOVABLE_H
