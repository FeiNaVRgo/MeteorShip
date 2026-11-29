#ifndef METEORSHIP_QUERIES_H
#define METEORSHIP_QUERIES_H

// Questions about entities that many systems ask: is it dead, where is it, which side
// is it on, where is the player.

#include <optional>
#include <utility>

#include <SFML/System/Vector2.hpp>

#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/Player.h"
#include "Components/Team.h"
#include "Components/Transform.h"
#include "ECS/ECS.h"

namespace ms::systems {
    // alive in the ECS, but its health ran out (only entities with Health can be dead)
    [[nodiscard]] inline bool isDead(ecs::ECS& ecs, const ecs::Entity entity) {
        const auto* health = ecs.tryGetComponent<components::Health>(entity);
        return health && health->dead;
    }

    [[nodiscard]] inline std::optional<sf::Vector2f> positionOf(ecs::ECS& ecs, const ecs::Entity entity) {
        const auto* transform = ecs.tryGetComponent<components::Transform>(entity);
        return transform ? std::optional(transform->getPosition()) : std::nullopt;
    }

    // the player's ship while it exists and isn't destroyed
    [[nodiscard]] inline std::optional<ecs::Entity> livingPlayer(ecs::ECS& ecs) {
        std::optional<ecs::Entity> player;
        ecs.view<components::Player>().each([&](const ecs::Entity entity, const components::Player&) {
            if (!player && !isDead(ecs, entity)) player = entity;
        });
        return player;
    }

    // Which side something fights on; projectiles keep the team of whoever fired them.
    [[nodiscard]] inline components::Team teamOf(ecs::ECS& ecs, const ecs::Entity entity) {
        if (!ecs.isEntityAlive(entity)) return components::Team::Neutral;
        if (ecs.hasComponent<components::Player>(entity)) return components::Team::Player;
        if (ecs.hasComponent<components::Enemy>(entity)) return components::Team::Enemy;
        return components::Team::Neutral;
    }

    // When exactly one of the two has component A: {that one, the other}.
    //   if (const auto pair = oneWith<Projectile>(ecs, a, b)) { auto [projectile, target] = *pair; ... }
    template<typename A>
    [[nodiscard]] std::optional<std::pair<ecs::Entity, ecs::Entity>> oneWith(ecs::ECS& ecs, const ecs::Entity first,
                                                                             const ecs::Entity second) {
        const bool firstHas = ecs.hasComponent<A>(first);
        if (firstHas == ecs.hasComponent<A>(second)) return std::nullopt;
        return firstHas ? std::pair{first, second} : std::pair{second, first};
    }
}

#endif //METEORSHIP_QUERIES_H
