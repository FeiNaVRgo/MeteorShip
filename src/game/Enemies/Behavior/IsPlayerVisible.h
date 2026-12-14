#ifndef METEORSHIP_ISPLAYERVISIBLE_H
#define METEORSHIP_ISPLAYERVISIBLE_H

#include <behaviortree_cpp/condition_node.h>

#include "game/Enemies/Behavior/EntityNode.h"

namespace ms::enemies::behavior {
    // SUCCESS while the player is within sight_range of the entity; also written to player_visible
    class IsPlayerVisible : public EntityNode<IsPlayerVisible, BT::ConditionNode, engine::ecs::Transform> {
    public:
        using EntityNode::EntityNode;
        static BT::PortsList providedPorts();
        BT::NodeStatus tickEntity(const NodeScope& scope);
    };
}

#endif //METEORSHIP_ISPLAYERVISIBLE_H
