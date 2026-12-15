#ifndef METEORSHIP_ENTITYNODE_H
#define METEORSHIP_ENTITYNODE_H

// The base for behavior tree nodes that act on the tree's own entity.
//
//   class MoveForward : public EntityNode<MoveForward, BT::SyncActionNode, Transform, Rigidbody> {
//       static BT::PortsList providedPorts() { return ports({BT::InputPort<float>("speed")}); }
//       BT::NodeStatus tickEntity(const NodeScope& scope) { ... }
//   };
//
// tick() reads bt_context, finds the world, and checks that the entity is alive and has
// every Required component; only then is tickEntity called. Any failure is FAILURE.

#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <behaviortree_cpp/tree_node.h>
#include <SFML/System/Vector2.hpp>

#include "game/Enemies/Behavior/EnemyContext.h"
#include "game/Ship/Player.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"

namespace ms::enemies::behavior {
    // what a node sees of the world on one tick
    struct NodeScope {
        engine::World& world;
        engine::ecs::ECS& ecs;
        engine::ecs::Entity self;
        std::optional<engine::ecs::Entity> player;
        float deltaTime;

        template<typename C>
        [[nodiscard]] C& get() const { return ecs.getComponent<C>(self); }

        // the player's position, when the context names a live player (that isn't self)
        [[nodiscard]] std::optional<sf::Vector2f> playerPosition() const {
            if (!player || *player == self || !ecs.hasComponent<ship::Player>(*player)) return std::nullopt;
            const auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(*player);
            return transform ? std::optional(transform->getPosition()) : std::nullopt;
        }
    };

    template<typename Derived, typename NodeKind, typename... Required>
    class EntityNode : public NodeKind {
    public:
        EntityNode(const std::string& name, const BT::NodeConfig& config) : NodeKind(name, config) {}

        // the bt_context port every entity node reads, plus the node's own
        static BT::PortsList ports(BT::PortsList own = {}) {
            own.insert(BT::InputPort<EnemyContext>(engine::behavior::ContextKey));
            return own;
        }

        BT::NodeStatus tick() override {
            const auto context = this->template getInput<EnemyContext>(engine::behavior::ContextKey);
            if (!context || !std::isfinite(context->deltaTime) || context->deltaTime < 0.f) return BT::NodeStatus::FAILURE;
            const auto world = context->world.lock();
            if (!world) return BT::NodeStatus::FAILURE;
            auto& ecs = world->getECS();
            if (!ecs.isEntityAlive(context->entity) || !(ecs.template hasComponent<Required>(context->entity) && ...)) {
                return BT::NodeStatus::FAILURE;
            }
            const NodeScope scope{*world, ecs, context->entity, context->playerEntity, context->deltaTime};
            return static_cast<Derived&>(*this).tickEntity(scope);
        }

    protected:
        // a number port that must be finite and not negative (a speed, a range...)
        [[nodiscard]] std::optional<float> nonNegativeInput(const std::string_view port) const {
            const auto value = this->template getInput<float>(std::string(port));
            if (!value || !std::isfinite(*value) || *value < 0.f) return std::nullopt;
            return *value;
        }
    };
}

#endif //METEORSHIP_ENTITYNODE_H
