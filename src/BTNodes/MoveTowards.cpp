#include "MoveTowards.h"

namespace ms::bt_nodes {
    BT::PortsList MoveTowards::providedPorts() {
        return ports({BT::InputPort<float>("speed")});
    }

    BT::NodeStatus MoveTowards::tickEntity(const NodeScope& scope) {
        const auto speed = nonNegativeInput("speed");
        if (!speed) return BT::NodeStatus::FAILURE;
        auto& velocity = scope.get<components::Rigidbody>().velocity;
        const auto player = scope.playerPosition();
        if (!player) {
            velocity = {};
            return BT::NodeStatus::FAILURE;
        }
        const auto direction = *player - scope.get<components::Transform>().getPosition();
        constexpr float arrived = 0.001f;
        velocity = direction.lengthSquared() <= arrived * arrived ? sf::Vector2f{} : direction.normalized() * *speed;
        return BT::NodeStatus::SUCCESS;
    }
}
