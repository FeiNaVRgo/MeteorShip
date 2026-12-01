#ifndef METEORSHIP_PROJECTILESPAWNER_H
#define METEORSHIP_PROJECTILESPAWNER_H

#include "ECS/ECS.h"
#include "Inventory/Spell.h"

namespace ms {
    class World;
}

namespace ms::systems {
    // Makes one projectile of a resolved spell, flying at angleRadians. Runs the
    // spell's on_init hooks and triggers "launch".
    ecs::Entity spawnProjectile(
        World& world,
        ecs::Entity owner,
        sf::Vector2f origin,
        float angleRadians,
        float speedMultiplier,
        const inventory::ShootableSpell& spell);

    // Casts one resolved spell, from a turret or a released payload: a utility spell
    // runs its function (with a CastContext), anything else becomes a projectile.
    // Returns the projectile, or NullEntity when none was made.
    ecs::Entity castSpell(
        World& world,
        ecs::Entity owner,
        sf::Vector2f origin,
        float angleRadians,
        float speedMultiplier,
        const inventory::ShootableSpell& spell);

    // Casts the projectile's payload from where it is, in its payload formation around
    // its heading. The new projectiles keep the parent's team.
    void releaseProjectilePayload(World& world, ecs::Entity projectileEntity);
}

#endif //METEORSHIP_PROJECTILESPAWNER_H
