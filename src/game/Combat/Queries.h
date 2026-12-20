#ifndef METEORSHIP_QUERIES_H
#define METEORSHIP_QUERIES_H

// Questions about entities that many systems ask: is it dead, where is it, which way does it
// point, which side is it on, where is the player.

#include <optional>
#include <utility>

#include <SFML/System/Vector2.hpp>

#include "game/Enemies/Enemy.h"
#include "game/Combat/Health.h"
#include "game/Ship/Player.h"
#include "game/Combat/Team.h"
#include "engine/Core/Math.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/ECS.h"

namespace ms::combat {
    // alive in the ECS, but its health ran out (only entities with Health can be dead)
    [[nodiscard]] inline bool isDead(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        const auto* health = ecs.tryGetComponent<Health>(entity);
        return health && health->dead;
    }

    [[nodiscard]] inline std::optional<sf::Vector2f> positionOf(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        const auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(entity);
        return transform ? std::optional(transform->getPosition()) : std::nullopt;
    }

    // the way its nose points, length 1 (0, 0 without a Transform)
    [[nodiscard]] inline sf::Vector2f forwardOf(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        const auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(entity);
        return transform ? engine::core::angleToVector(transform->getRotation()) : sf::Vector2f{};
    }

    // the player's ship while it exists and isn't destroyed
    [[nodiscard]] inline std::optional<engine::ecs::Entity> livingPlayer(engine::ecs::ECS& ecs) {
        std::optional<engine::ecs::Entity> player;
        ecs.view<ship::Player>().each([&](const engine::ecs::Entity entity, const ship::Player&) {
            if (!player && !isDead(ecs, entity)) player = entity;
        });
        return player;
    }

    // Which side something fights on; projectiles keep the team of whoever fired them.
    [[nodiscard]] inline Team teamOf(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        if (!ecs.isEntityAlive(entity)) return Team::Neutral;
        if (ecs.hasComponent<ship::Player>(entity)) return Team::Player;
        if (ecs.hasComponent<enemies::Enemy>(entity)) return Team::Enemy;
        return Team::Neutral;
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
