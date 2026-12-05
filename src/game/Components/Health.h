#ifndef METEORSHIP_HEALTH_H
#define METEORSHIP_HEALTH_H

#include <algorithm>

#include "engine/ECS/Entity.h"

namespace ms::components {
    struct Health {
        float current = 100.f;
        float max = 100.f;
        // set by HealthSystem once removal has been requested, so a dead entity
        // is only queued for removal once even across several simulation steps
        bool dead = false;
        // who dealt the most recent damage (the projectile's owner); NullEntity if unknown
        engine::ecs::Entity lastAttacker = engine::ecs::NullEntity;

        // After taking damage the entity ignores further damage for this many
        // seconds (0 = never invulnerable). HealthSystem counts invulnerableFor down.
        float invulnerabilityTime = 0.f;
        float invulnerableFor = 0.f;

        // Only the number: returns false when the damage was ignored (dead or
        // invulnerable). Gameplay damage goes through systems::dealDamage
        // (Systems/Health/Damage.h; Lua: ecs:damage), which calls this and also credits
        // the attacker, flashes the target and runs the "hit" effects.
        bool applyDamage(const float amount) {
            if (dead || invulnerableFor > 0.f) return false;
            current = std::max(0.f, current - amount);
            invulnerableFor = invulnerabilityTime;
            return true;
        }

        void heal(const float amount) {
            current = std::min(max, current + amount);
        }

        [[nodiscard]] bool isDepleted() const { return current <= 0.f; }
    };
}

#endif //METEORSHIP_HEALTH_H
