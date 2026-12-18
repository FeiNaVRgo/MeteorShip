#ifndef METEORSHIP_HEALTH_H
#define METEORSHIP_HEALTH_H

#include <algorithm>

#include "engine/ECS/Entity.h"
#include "engine/ECS/ComponentMark.h"

namespace ms::combat {
    struct MS_COMPONENT_WITH(.methods = true, .save = true) Health {
        float current = 100.f;
        float max = 100.f;
        // set by HealthSystem once removal has been requested, so a dead entity
        // is only queued for removal once even across several simulation steps
        MS_NOT_SAVED bool dead = false;
        // who dealt the most recent damage (the projectile's owner); NullEntity if unknown
        MS_NOT_SAVED engine::ecs::Entity lastAttacker = engine::ecs::NullEntity;

        // After taking damage the entity ignores further damage for this many
        // seconds (0 = never invulnerable). HealthSystem counts invulnerableFor down.
        float invulnerabilityTime = 0.f;
        float invulnerableFor = 0.f;

        // Only the number: returns false when the damage was ignored (dead or
        // invulnerable). Gameplay damage goes through combat::dealDamage
        // (Combat/DealDamage.h; Lua: ecs:damage), which calls this and also credits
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
