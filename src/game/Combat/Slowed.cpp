#include "game/Combat/Slowed.h"

#include <algorithm>

#include "engine/ECS/Pace.h"
#include "engine/Physics/Rigidbody.h"
#include "game/Combat/Damage.h"
#include "game/Combat/Health.h"

namespace ms::combat {
    bool slowDown(engine::ecs::ECS& ecs, const engine::ecs::Entity target, float amount, const float seconds) {
        if (!ecs.isEntityAlive(target) || !ecs.hasComponent<engine::physics::Rigidbody>(target)) return false;
        if (const auto* health = ecs.tryGetComponent<Health>(target); health && (health->dead || health->isDepleted())) return false;
        if (const auto* resistances = ecs.tryGetComponent<Resistances>(target)) amount *= std::max(0.f, resistances->slow);
        if (!(amount > 0.f) || !(seconds > 0.f)) return false;
        const Slowed::Slow slow{std::min(amount, 1.f), seconds};
        auto* slowed = ecs.tryGetComponent<Slowed>(target);
        if (!slowed) slowed = &ecs.addComponent<Slowed>(target);
        const auto covers = [](const Slowed::Slow& one, const Slowed::Slow& other) {
            return one.amount >= other.amount && one.timeLeft >= other.timeLeft;
        };
        if (std::ranges::any_of(slowed->slows, [&](const Slowed::Slow& one) { return covers(one, slow); })) return true;
        std::erase_if(slowed->slows, [&](const Slowed::Slow& one) { return covers(slow, one); });
        slowed->slows.push_back(slow);
        settlePace(ecs, target);
        return true;
    }

    void settlePace(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        auto* slowed = ecs.tryGetComponent<Slowed>(entity);
        if (!slowed) return;
        if (slowed->slows.empty()) {
            ecs.removeComponent<Slowed>(entity);
            ecs.removeComponent<engine::ecs::Pace>(entity);
            return;
        }
        slowed->amount = std::ranges::max(slowed->slows, {}, &Slowed::Slow::amount).amount;
        const float rate = 1.f - slowed->amount;
        if (auto* pace = ecs.tryGetComponent<engine::ecs::Pace>(entity)) pace->rate = rate;
        else ecs.addComponent<engine::ecs::Pace>(entity, engine::ecs::Pace{rate});
    }
}
