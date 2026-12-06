#include "game/Systems/Physics/CollisionResponse.h"

#include <algorithm>
#include <cmath>

#include "engine/Components/Immovable.h"
#include "game/Components/Player.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"

namespace ms::systems {
    bool resolveCollision(engine::World& world, const engine::Event::CollisionDetected& event) {
        auto& ecs = world.getECS();
        const auto first = event.first;
        const auto second = event.second;
        if (!ecs.isEntityAlive(first) || !ecs.isEntityAlive(second) ||
            !ecs.hasComponent<engine::components::Transform>(first) ||
            !ecs.hasComponent<engine::components::Transform>(second)) {
            return false;
        }

        if (!std::isfinite(event.penetration) || event.penetration <= 0.f ||
            !std::isfinite(event.normal.x) || !std::isfinite(event.normal.y)) {
            return false;
        }

        const bool firstHasBody = ecs.hasComponent<engine::components::Rigidbody>(first);
        const bool secondHasBody = ecs.hasComponent<engine::components::Rigidbody>(second);
        const bool firstIsPlayer = ecs.hasComponent<components::Player>(first);
        const bool secondIsPlayer = ecs.hasComponent<components::Player>(second);

        // The ship isn't pushed around by enemies, but something Immovable (a rock) moves
        // for nobody: against one, the other side gives way, the ship too. Two immovable
        // things push each other apart.
        const bool firstIsImmovable = ecs.hasComponent<engine::components::Immovable>(first);
        const bool secondIsImmovable = ecs.hasComponent<engine::components::Immovable>(second);
        const bool againstImmovable = firstIsImmovable != secondIsImmovable;
        const auto inverseMassOf = [againstImmovable](const bool hasBody, const bool isPlayer, const bool isImmovable) {
            if (!hasBody) return 0.f;
            if (againstImmovable) return isImmovable ? 0.f : 1.f;
            return isPlayer ? 0.f : 1.f;
        };
        const float firstInverseMass = inverseMassOf(firstHasBody, firstIsPlayer, firstIsImmovable);
        const float secondInverseMass = inverseMassOf(secondHasBody, secondIsPlayer, secondIsImmovable);
        const float inverseMassSum = firstInverseMass + secondInverseMass;
        if (inverseMassSum == 0.f) {
            return false;
        }

        const float normalLengthSquared =
            event.normal.x * event.normal.x +
            event.normal.y * event.normal.y;
        if (normalLengthSquared <= 1e-12f) {
            return false;
        }
        const auto normal = event.normal / std::sqrt(normalLengthSquared);

        constexpr float penetrationSlop = 0.5f;
        const float correctionDepth = std::max(event.penetration - penetrationSlop, 0.f);
        const bool correctedPosition = correctionDepth > 0.f;
        const auto correction = normal * (correctionDepth / inverseMassSum);
        const auto firstCorrection = -correction * firstInverseMass;
        const auto secondCorrection = correction * secondInverseMass;
        ecs.getComponent<engine::components::Transform>(first).move(firstCorrection);
        ecs.getComponent<engine::components::Transform>(second).move(secondCorrection);

        const auto firstVelocity = firstHasBody
                                       ? ecs.getComponent<engine::components::Rigidbody>(first).velocity
                                       : sf::Vector2f{};
        const auto secondVelocity = secondHasBody
                                        ? ecs.getComponent<engine::components::Rigidbody>(second).velocity
                                        : sf::Vector2f{};
        const auto relativeVelocity = secondVelocity - firstVelocity;
        const float normalVelocity =
            relativeVelocity.x * normal.x + relativeVelocity.y * normal.y;
        if (normalVelocity >= 0.f) {
            return correctedPosition;
        }

        const float impulseMagnitude = -normalVelocity / inverseMassSum;
        const auto impulse = normal * impulseMagnitude;
        if (firstHasBody) {
            ecs.getComponent<engine::components::Rigidbody>(first).velocity -=
                impulse * firstInverseMass;
        }
        if (secondHasBody) {
            ecs.getComponent<engine::components::Rigidbody>(second).velocity +=
                impulse * secondInverseMass;
        }
        return correctedPosition;
    }
}
