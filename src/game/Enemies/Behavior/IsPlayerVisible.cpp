#include "game/Enemies/Behavior/IsPlayerVisible.h"

#include "engine/Core/Math.h"

namespace ms::bt_nodes {
    BT::PortsList IsPlayerVisible::providedPorts() {
        return ports({BT::InputPort<float>("sight_range"), BT::OutputPort<bool>("player_visible")});
    }

    BT::NodeStatus IsPlayerVisible::tickEntity(const NodeScope& scope) {
        const auto sightRange = nonNegativeInput("sight_range");
        if (!sightRange) return BT::NodeStatus::FAILURE;
        const auto player = scope.playerPosition();
        const bool visible = player && engine::utility::squaredDistance(scope.get<engine::components::Transform>().getPosition(),
                                                                *player) <= *sightRange * *sightRange;
        setOutput("player_visible", visible);
        return visible ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
    }
}
