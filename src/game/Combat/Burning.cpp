#include "game/Combat/Burning.h"

#include <algorithm>
#include <cmath>

#include "game/Combat/Health.h"

namespace ms::combat {
    bool setOnFire(engine::ecs::ECS& ecs, const engine::ecs::Entity target, const float perSecond, const float seconds,
                   const engine::ecs::Entity source) {
        if (!(perSecond > 0.f) || !(seconds > 0.f) || !ecs.isEntityAlive(target)) return false;
        const auto* health = ecs.tryGetComponent<Health>(target);
        if (!health || health->dead || health->isDepleted()) return false;
        constexpr float MostHits = 1e6f; // a script's "forever"
        const int hits = std::max(1, static_cast<int>(std::lround(std::min(seconds / Burning::HitEvery, MostHits))));
        if (auto* burning = ecs.tryGetComponent<Burning>(target)) {
            // (its next hit comes when it would have: being lit again and again never puts it off)
            burning->hitsLeft = std::max(burning->hitsLeft, hits);
            burning->perSecond = std::max(burning->perSecond, perSecond);
            burning->source = source;
        } else {
            ecs.addComponent<Burning>(target, Burning{.perSecond = perSecond, .hitsLeft = hits, .source = source});
        }
        return true;
    }
}
