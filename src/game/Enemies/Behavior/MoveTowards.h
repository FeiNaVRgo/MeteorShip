#ifndef METEORSHIP_MOVETOWARDS_H
#define METEORSHIP_MOVETOWARDS_H

#include <behaviortree_cpp/action_node.h>

#include "game/Enemies/Behavior/EntityNode.h"
#include "engine/Physics/Rigidbody.h"

namespace ms::bt_nodes {
    // steers the entity to `speed` straight at the player (to a stop without one);
    // Rigidbody::steer, so knockback shows
    class MoveTowards
        : public EntityNode<MoveTowards, BT::SyncActionNode, engine::components::Transform, engine::components::Rigidbody> {
    public:
        using EntityNode::EntityNode;
        static BT::PortsList providedPorts();
        BT::NodeStatus tickEntity(const NodeScope& scope);
    };
}

#endif // METEORSHIP_MOVETOWARDS_H
