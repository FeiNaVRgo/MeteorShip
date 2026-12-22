#ifndef METEORSHIP_PACE_H
#define METEORSHIP_PACE_H

// How fast time goes by for an entity. What moves it, thinks for it or reloads its weapons counts
// its own seconds times this (paceOf), so at a half it does everything half as fast, and at 0 it
// stands still. An entity without a Pace goes at 1.

#include "engine/ECS/ECS.h"
#include "engine/ECS/Entity.h"

namespace ms::engine::ecs {
    struct Pace {
        float rate = 1.f; // 0 or more
    };

    [[nodiscard]] inline float paceOf(ECS& ecs, const Entity entity) {
        const auto* pace = ecs.tryGetComponent<Pace>(entity);
        return pace ? pace->rate : 1.f;
    }
}

#endif //METEORSHIP_PACE_H
