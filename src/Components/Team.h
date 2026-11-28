#ifndef METEORSHIP_TEAM_H
#define METEORSHIP_TEAM_H

#include <cstdint>

#include "Components/Enemy.h"
#include "Components/Player.h"
#include "ECS/ECS.h"

namespace ms::components {
    // Which side something fights on. Projectiles remember the team of whoever fired
    // them, so a shot keeps its side even after the shooter is destroyed.
    enum class Team : std::uint8_t {
        Neutral, // hits anything (a projectile whose owner was unknown)
        Player,
        Enemy
    };

    inline Team teamOf(ecs::ECS& ecs, const ecs::Entity entity) {
        if (!ecs.isEntityAlive(entity)) return Team::Neutral;
        if (ecs.hasComponent<Player>(entity)) return Team::Player;
        if (ecs.hasComponent<Enemy>(entity)) return Team::Enemy;
        return Team::Neutral;
    }
}

#endif //METEORSHIP_TEAM_H
