#include "game/Enemies/Behavior/RotateTowards.h"

#include <algorithm>
#include <cmath>

#include "engine/Core/Math.h"

namespace ms::bt_nodes {
    BT::PortsList RotateTowards::providedPorts() {
        return ports({BT::InputPort<float>("speed")});
    }

    BT::NodeStatus RotateTowards::tickEntity(const NodeScope& scope) {
        const auto speed = nonNegativeInput("speed");
        const auto player = scope.playerPosition();
        if (!speed || !player) return BT::NodeStatus::FAILURE;
        auto& transform = scope.get<engine::components::Transform>();
        const auto direction = *player - transform.getPosition();
        if (!engine::utility::isFinite(direction)) return BT::NodeStatus::FAILURE;
        if (direction == sf::Vector2f{}) return BT::NodeStatus::SUCCESS;

        const float currentDegrees = transform.getRotation().asDegrees();
        const float maxTurn = *speed * scope.deltaTime;
        if (!std::isfinite(currentDegrees) || !std::isfinite(maxTurn)) return BT::NodeStatus::FAILURE;
        const float difference =
            std::remainder(engine::utility::rotationFromDirection(direction).asDegrees() - currentDegrees, 360.f);
        transform.rotate(sf::degrees(std::clamp(difference, -maxTurn, maxTurn)));
        return BT::NodeStatus::SUCCESS;
    }
}
