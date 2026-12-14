#ifndef METEORSHIP_ROTATETOWARDS_H
#define METEORSHIP_ROTATETOWARDS_H

#include <behaviortree_cpp/action_node.h>

#include "game/Enemies/Behavior/EntityNode.h"

namespace ms::enemies::behavior {
    // turns the entity's nose towards the player by at most `speed` degrees per second
    class RotateTowards : public EntityNode<RotateTowards, BT::SyncActionNode, engine::ecs::Transform> {
    public:
        using EntityNode::EntityNode;
        static BT::PortsList providedPorts();
        BT::NodeStatus tickEntity(const NodeScope& scope);
    };
}

#endif //METEORSHIP_ROTATETOWARDS_H
