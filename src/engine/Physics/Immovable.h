#ifndef METEORSHIP_IMMOVABLE_H
#define METEORSHIP_IMMOVABLE_H

namespace ms::engine::components {
    // Moves for nobody when things collide: whatever bumps into it gives way, the ship
    // too (a rock, a station's wall). Two immovable things push each other apart.
    struct Immovable {};
}

#endif //METEORSHIP_IMMOVABLE_H
