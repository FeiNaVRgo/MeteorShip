#include "MoveForward.h"

#include <cmath>

#include "Utility/Math.h"

namespace ms::bt_nodes {
    BT::PortsList MoveForward::providedPorts() {
        return ports({BT::InputPort<float>("speed")});
    }

    BT::NodeStatus MoveForward::tickEntity(const NodeScope& scope) {
        const auto speed = nonNegativeInput("speed");
        const auto rotation = scope.get<components::Transform>().getRotation();
        if (!speed || !std::isfinite(rotation.asDegrees())) return BT::NodeStatus::FAILURE;
        scope.get<components::Rigidbody>().velocity = utility::angleToVector(rotation) * *speed;
        return BT::NodeStatus::SUCCESS;
    }
}
