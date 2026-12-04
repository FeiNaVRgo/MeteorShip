// Ticking behavior trees whose nodes spawn or remove trees (ECS audit, ECS1). The game's
// Lua nodes do this through world:spawn_enemy; here plain C++ actions stand in for them.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <behaviortree_cpp/bt_factory.h>

#include "TestFramework.h"
#include "BTNodes/BTContext.h"
#include "Components/BehaviorTree.h"
#include "Components/ChunkMember.h"
#include "ECS/ECS.h"
#include "Systems/Behavior/TreeTicking.h"

using namespace ms;

namespace {
    // a tree with a blackboard like the game's enemies have
    components::BehaviorTree makeTree(BT::BehaviorTreeFactory& factory, const std::string& body,
                                      const ecs::Entity entity) {
        auto blackboard = BT::Blackboard::create();
        blackboard->set("bt_context", bt_nodes::BTContext{.entity = entity});
        const auto xml = R"(<root BTCPP_format="4"><BehaviorTree ID="Main">)" + body + "</BehaviorTree></root>";
        return {.BTTree = std::make_shared<BT::Tree>(factory.createTreeFromText(xml, blackboard)),
                .blackboard = blackboard};
    }

    ecs::Entity withTree(ecs::ECS& ecs, BT::BehaviorTreeFactory& factory, const std::string& body) {
        const auto entity = ecs.createEntity();
        ecs.addComponent<components::BehaviorTree>(entity, makeTree(factory, body, entity));
        return entity;
    }
}

TEST(trees_spawned_by_a_tree_tick_from_the_next_step) {
    BT::BehaviorTreeFactory factory;
    ecs::ECS ecs;
    int spawnerTicks = 0;
    int spawnedTicks = 0;
    factory.registerSimpleAction("Count", [&](BT::TreeNode&) {
        ++spawnedTicks;
        return BT::NodeStatus::SUCCESS;
    });
    factory.registerSimpleAction("Spawn", [&](BT::TreeNode&) {
        ++spawnerTicks;
        // enough new trees that the pool's storage has to move mid-step
        for (int i = 0; i < 64; ++i) withTree(ecs, factory, "<Count/>");
        return BT::NodeStatus::SUCCESS;
    });
    withTree(ecs, factory, "<Spawn/>");

    std::vector<systems::DueTree> due;
    systems::tickBehaviorTrees(ecs, 0.1f, due);
    CHECK(spawnerTicks == 1);
    CHECK(spawnedTicks == 0);
    systems::tickBehaviorTrees(ecs, 0.1f, due);
    CHECK(spawnerTicks == 2);
    CHECK(spawnedTicks == 64);
    CHECK(ecs.count<components::BehaviorTree>() == 129);
    CHECK(due.empty());
}

TEST(a_tree_removed_or_put_to_sleep_by_an_earlier_one_does_not_tick) {
    BT::BehaviorTreeFactory factory;
    ecs::ECS ecs;
    int ticks = 0;
    ecs::Entity removed = ecs::NullEntity;
    ecs::Entity asleep = ecs::NullEntity;
    factory.registerSimpleAction("Count", [&](BT::TreeNode&) {
        ++ticks;
        return BT::NodeStatus::SUCCESS;
    });
    factory.registerSimpleAction("Interfere", [&](BT::TreeNode&) {
        ecs.removeComponent<components::BehaviorTree>(removed);
        ecs.addComponent<components::Dormant>(asleep);
        return BT::NodeStatus::SUCCESS;
    });
    withTree(ecs, factory, "<Interfere/>"); // first in the pool, so it ticks first
    removed = withTree(ecs, factory, "<Count/>");
    asleep = withTree(ecs, factory, "<Count/>");

    std::vector<systems::DueTree> due;
    systems::tickBehaviorTrees(ecs, 0.1f, due);
    CHECK(ticks == 0);
}

TEST(a_tree_that_removes_itself_finishes_its_tick_and_then_goes) {
    BT::BehaviorTreeFactory factory;
    ecs::ECS ecs;
    int ticks = 0;
    ecs::Entity self = ecs::NullEntity;
    factory.registerSimpleAction("RemoveSelf", [&](BT::TreeNode&) {
        ecs.removeComponent<components::BehaviorTree>(self);
        return BT::NodeStatus::SUCCESS;
    });
    factory.registerSimpleAction("Count", [&](BT::TreeNode&) {
        ++ticks;
        return BT::NodeStatus::SUCCESS;
    });
    self = withTree(ecs, factory, "<Sequence><RemoveSelf/><Count/></Sequence>");
    const std::weak_ptr<BT::Tree> tree = ecs.getComponent<components::BehaviorTree>(self).BTTree;

    std::vector<systems::DueTree> due;
    systems::tickBehaviorTrees(ecs, 0.1f, due);
    CHECK(ticks == 1);
    CHECK(!ecs.hasComponent<components::BehaviorTree>(self));
    CHECK(tree.expired());
}

TEST(trees_get_the_step_time_and_empty_ones_are_skipped) {
    BT::BehaviorTreeFactory factory;
    ecs::ECS ecs;
    float seen = 0.f;
    factory.registerSimpleAction("ReadTime", [&](BT::TreeNode& node) {
        seen = std::as_const(node).config().blackboard->get<bt_nodes::BTContext>("bt_context").deltaTime;
        return BT::NodeStatus::SUCCESS;
    });
    // what ecs:add_behavior_tree(e) makes from Lua: no tree, no blackboard
    ecs.addComponent<components::BehaviorTree>(ecs.createEntity());
    withTree(ecs, factory, "<ReadTime/>");

    std::vector<systems::DueTree> due;
    systems::tickBehaviorTrees(ecs, 0.25f, due);
    CHECK(seen == 0.25f);
}
