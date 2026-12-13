#include "game/Enemies/Behavior/MoveTowards.h"

namespace ms::bt_nodes {
    BT::PortsList MoveTowards::providedPorts() {
        return ports({BT::InputPort<float>("speed")});
    }

    BT::NodeStatus MoveTowards::tickEntity(const NodeScope& scope) {
        const auto speed = nonNegativeInput("speed");
        if (!speed) return BT::NodeStatus::FAILURE;
        // steered, not set, so knockback still shows (see Rigidbody::steer)
        auto& body = scope.get<engine::components::Rigidbody>();
        const auto player = scope.playerPosition();
        if (!player) {
            body.steer({});
            return BT::NodeStatus::FAILURE;
        }
        const auto direction = *player - scope.get<engine::components::Transform>().getPosition();
        constexpr float arrived = 0.001f;
        body.steer(direction.lengthSquared() <= arrived * arrived ? sf::Vector2f{} : direction.normalized() * *speed);
        return BT::NodeStatus::SUCCESS;
    }
}
