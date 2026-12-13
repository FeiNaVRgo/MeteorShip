#ifndef METEORSHIP_MOVEFORWARD_H
#define METEORSHIP_MOVEFORWARD_H

#include <behaviortree_cpp/action_node.h>

#include "game/Enemies/Behavior/EntityNode.h"
#include "engine/Physics/Rigidbody.h"

namespace ms::bt_nodes {
    // steers the entity to `speed` along its nose (Rigidbody::steer, so knockback shows)
    class MoveForward
        : public EntityNode<MoveForward, BT::SyncActionNode, engine::components::Transform, engine::components::Rigidbody> {
    public:
        using EntityNode::EntityNode;
        static BT::PortsList providedPorts();
        BT::NodeStatus tickEntity(const NodeScope& scope);
    };
}

#endif // METEORSHIP_MOVEFORWARD_H
