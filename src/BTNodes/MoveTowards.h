#ifndef METEORSHIP_MOVETOWARDS_H
#define METEORSHIP_MOVETOWARDS_H

#include <behaviortree_cpp/action_node.h>

#include "BTNodes/EntityNode.h"
#include "Components/Rigidbody.h"

namespace ms::bt_nodes {
    // sets the entity's velocity to `speed` straight at the player (zero without one)
    class MoveTowards
        : public EntityNode<MoveTowards, BT::SyncActionNode, components::Transform, components::Rigidbody> {
    public:
        using EntityNode::EntityNode;
        static BT::PortsList providedPorts();
        BT::NodeStatus tickEntity(const NodeScope& scope);
    };
}

#endif // METEORSHIP_MOVETOWARDS_H
