#ifndef METEORSHIP_MOVEFORWARD_H
#define METEORSHIP_MOVEFORWARD_H

#include <behaviortree_cpp/action_node.h>

#include "BTNodes/EntityNode.h"
#include "Components/Rigidbody.h"

namespace ms::bt_nodes {
    // sets the entity's velocity to `speed` along its nose
    class MoveForward
        : public EntityNode<MoveForward, BT::SyncActionNode, components::Transform, components::Rigidbody> {
    public:
        using EntityNode::EntityNode;
        static BT::PortsList providedPorts();
        BT::NodeStatus tickEntity(const NodeScope& scope);
    };
}

#endif // METEORSHIP_MOVEFORWARD_H
