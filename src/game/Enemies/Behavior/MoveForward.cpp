#include "game/Enemies/Behavior/MoveForward.h"

#include <cmath>

#include "engine/Core/Math.h"

namespace ms::enemies::behavior {
    BT::PortsList MoveForward::providedPorts() {
        return ports({BT::InputPort<float>("speed")});
    }

    BT::NodeStatus MoveForward::tickEntity(const NodeScope& scope) {
        const auto speed = nonNegativeInput("speed");
        const auto rotation = scope.get<engine::ecs::Transform>().getRotation();
        if (!speed || !std::isfinite(rotation.asDegrees())) return BT::NodeStatus::FAILURE;
        // steered, not set, so knockback still shows (see Rigidbody::steer)
        scope.get<engine::physics::Rigidbody>().steer(engine::core::angleToVector(rotation) * *speed);
        return BT::NodeStatus::SUCCESS;
    }
}
