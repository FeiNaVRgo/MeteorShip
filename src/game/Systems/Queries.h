#ifndef METEORSHIP_QUERIES_H
#define METEORSHIP_QUERIES_H

// Questions about entities that many systems ask: is it dead, where is it, which side
// is it on, where is the player.

#include <optional>
#include <utility>

#include <SFML/System/Vector2.hpp>

#include "game/Components/Enemy.h"
#include "game/Components/Health.h"
#include "game/Components/Player.h"
#include "engine/Components/Team.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/ECS.h"

namespace ms::systems {
    // alive in the ECS, but its health ran out (only entities with Health can be dead)
    [[nodiscard]] inline bool isDead(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        const auto* health = ecs.tryGetComponent<components::Health>(entity);
        return health && health->dead;
    }

    [[nodiscard]] inline std::optional<sf::Vector2f> positionOf(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        const auto* transform = ecs.tryGetComponent<engine::components::Transform>(entity);
        return transform ? std::optional(transform->getPosition()) : std::nullopt;
    }

    // the player's ship while it exists and isn't destroyed
    [[nodiscard]] inline std::optional<engine::ecs::Entity> livingPlayer(engine::ecs::ECS& ecs) {
        std::optional<engine::ecs::Entity> player;
        ecs.view<components::Player>().each([&](const engine::ecs::Entity entity, const components::Player&) {
            if (!player && !isDead(ecs, entity)) player = entity;
        });
        return player;
    }

    // Which side something fights on; projectiles keep the team of whoever fired them.
    [[nodiscard]] inline engine::components::Team teamOf(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        if (!ecs.isEntityAlive(entity)) return engine::components::Team::Neutral;
        if (ecs.hasComponent<components::Player>(entity)) return engine::components::Team::Player;
        if (ecs.hasComponent<components::Enemy>(entity)) return engine::components::Team::Enemy;
        return engine::components::Team::Neutral;
    }

    // When exactly one of the two has component A: {that one, the other}.
    //   if (const auto pair = oneWith<Projectile>(ecs, a, b)) { auto [projectile, target] = *pair; ... }
    template<typename A>
    [[nodiscard]] std::optional<std::pair<engine::ecs::Entity, engine::ecs::Entity>> oneWith(engine::ecs::ECS& ecs, const engine::ecs::Entity first,
                                                                             const engine::ecs::Entity second) {
        const bool firstHas = ecs.hasComponent<A>(first);
        if (firstHas == ecs.hasComponent<A>(second)) return std::nullopt;
        return firstHas ? std::pair{first, second} : std::pair{second, first};
    }
}

#endif //METEORSHIP_QUERIES_H
