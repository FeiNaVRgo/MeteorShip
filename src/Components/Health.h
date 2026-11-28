#ifndef METEORSHIP_HEALTH_H
#define METEORSHIP_HEALTH_H

#include <algorithm>

#include "ECS/ECS.h"

namespace ms::components {
    struct Health {
        float current = 100.f;
        float max = 100.f;
        // set by HealthSystem once removal has been requested, so a dead entity
        // is only queued for removal once even across several simulation steps
        bool dead = false;
        // who dealt the most recent damage (the projectile's owner); NullEntity if unknown
        ecs::Entity lastAttacker = ecs::NullEntity;

        void applyDamage(const float amount) {
            current = std::max(0.f, current - amount);
        }

        void heal(const float amount) {
            current = std::min(max, current + amount);
        }

        [[nodiscard]] bool isDepleted() const { return current <= 0.f; }
    };
}

#endif //METEORSHIP_HEALTH_H
