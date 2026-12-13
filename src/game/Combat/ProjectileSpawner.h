#ifndef METEORSHIP_PROJECTILESPAWNER_H
#define METEORSHIP_PROJECTILESPAWNER_H

#include "engine/ECS/ECS.h"
#include "game/Inventory/Spell.h"

namespace ms::engine {
    class World;
}
namespace ms::systems {
    // Makes one projectile of a resolved spell, flying at angleRadians. Runs the
    // spell's on_init hooks and triggers "launch".
    engine::ecs::Entity spawnProjectile(
        engine::World& world,
        engine::ecs::Entity owner,
        sf::Vector2f origin,
        float angleRadians,
        float speedMultiplier,
        const inventory::ShootableSpell& spell);

    // Casts one resolved spell, from a turret or a released payload: a utility spell
    // runs its function (with a CastContext), anything else becomes a projectile.
    // Returns the projectile, or NullEntity when none was made.
    engine::ecs::Entity castSpell(
        engine::World& world,
        engine::ecs::Entity owner,
        sf::Vector2f origin,
        float angleRadians,
        float speedMultiplier,
        const inventory::ShootableSpell& spell);

    // Casts the projectile's payload from where it is, in its payload formation around
    // its heading. The new projectiles keep the parent's team.
    void releaseProjectilePayload(engine::World& world, engine::ecs::Entity projectileEntity);
}

#endif //METEORSHIP_PROJECTILESPAWNER_H
