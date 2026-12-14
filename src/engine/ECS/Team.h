#ifndef METEORSHIP_TEAM_H
#define METEORSHIP_TEAM_H

#include <cstdint>

namespace ms::engine::ecs {
    // Which side something fights on (MeteorShip's combat::teamOf works it out for an entity).
    // Projectiles remember the team of whoever fired them, so a shot keeps its side
    // even after the shooter is destroyed.
    enum class Team : std::uint8_t {
        Neutral, // hits anything (a projectile whose owner was unknown)
        Player,
        Enemy
    };
}

#endif //METEORSHIP_TEAM_H
