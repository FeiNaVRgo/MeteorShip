// Ticking behavior trees whose nodes spawn or remove trees (ECS audit, ECS1). The game's
// Lua nodes do this through world:spawn_enemy; here plain C++ actions stand in for them.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <behaviortree_cpp/bt_factory.h>

#include "TestFramework.h"
#include "engine/Behavior/BTContext.h"
#include "engine/Behavior/BehaviorTree.h"
#include "engine/Spatial/ChunkMember.h"
#include "engine/ECS/ECS.h"
#include "engine/Behavior/TreeTicking.h"

using namespace ms;

namespace {
    // a tree with a blackboard like the game's enemies have
    engine::behavior::BehaviorTree makeTree(BT::BehaviorTreeFactory& factory, const std::string& body,
                                      const engine::ecs::Entity entity) {
        auto blackboard = BT::Blackboard::create();
        blackboard->set("bt_context", engine::behavior::BTContext{.entity = entity});
        const auto xml = R"(<root BTCPP_format="4"><BehaviorTree ID="Main">)" + body + "</BehaviorTree></root>";
        return {.BTTree = std::make_shared<BT::Tree>(factory.createTreeFromText(xml, blackboard)),
                .blackboard = blackboard};
    }

    engine::ecs::Entity withTree(engine::ecs::ECS& ecs, BT::BehaviorTreeFactory& factory, const std::string& body) {
        const auto entity = ecs.createEntity();
        ecs.addComponent<engine::behavior::BehaviorTree>(entity, makeTree(factory, body, entity));
        return entity;
    }
}

TEST(trees_spawned_by_a_tree_tick_from_the_next_step) {
    BT::BehaviorTreeFactory factory;
    engine::ecs::ECS ecs;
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

    std::vector<engine::behavior::DueTree> due;
    engine::behavior::tickBehaviorTrees(ecs, 0.1f, due);
    CHECK(spawnerTicks == 1);
    CHECK(spawnedTicks == 0);
    engine::behavior::tickBehaviorTrees(ecs, 0.1f, due);
    CHECK(spawnerTicks == 2);
    CHECK(spawnedTicks == 64);
    CHECK(ecs.count<engine::behavior::BehaviorTree>() == 129);
    CHECK(due.empty());
}

TEST(a_tree_removed_or_put_to_sleep_by_an_earlier_one_does_not_tick) {
    BT::BehaviorTreeFactory factory;
    engine::ecs::ECS ecs;
    int ticks = 0;
    engine::ecs::Entity removed = engine::ecs::NullEntity;
    engine::ecs::Entity asleep = engine::ecs::NullEntity;
    factory.registerSimpleAction("Count", [&](BT::TreeNode&) {
        ++ticks;
        return BT::NodeStatus::SUCCESS;
    });
    factory.registerSimpleAction("Interfere", [&](BT::TreeNode&) {
        ecs.removeComponent<engine::behavior::BehaviorTree>(removed);
        ecs.addComponent<engine::spatial::Dormant>(asleep);
        return BT::NodeStatus::SUCCESS;
    });
    withTree(ecs, factory, "<Interfere/>"); // first in the pool, so it ticks first
    removed = withTree(ecs, factory, "<Count/>");
    asleep = withTree(ecs, factory, "<Count/>");

    std::vector<engine::behavior::DueTree> due;
    engine::behavior::tickBehaviorTrees(ecs, 0.1f, due);
    CHECK(ticks == 0);
}

TEST(a_tree_that_removes_itself_finishes_its_tick_and_then_goes) {
    BT::BehaviorTreeFactory factory;
    engine::ecs::ECS ecs;
    int ticks = 0;
    engine::ecs::Entity self = engine::ecs::NullEntity;
    factory.registerSimpleAction("RemoveSelf", [&](BT::TreeNode&) {
        ecs.removeComponent<engine::behavior::BehaviorTree>(self);
        return BT::NodeStatus::SUCCESS;
    });
    factory.registerSimpleAction("Count", [&](BT::TreeNode&) {
        ++ticks;
        return BT::NodeStatus::SUCCESS;
    });
    self = withTree(ecs, factory, "<Sequence><RemoveSelf/><Count/></Sequence>");
    const std::weak_ptr<BT::Tree> tree = ecs.getComponent<engine::behavior::BehaviorTree>(self).BTTree;

    std::vector<engine::behavior::DueTree> due;
    engine::behavior::tickBehaviorTrees(ecs, 0.1f, due);
    CHECK(ticks == 1);
    CHECK(!ecs.hasComponent<engine::behavior::BehaviorTree>(self));
    CHECK(tree.expired());
}

TEST(trees_get_the_step_time_and_empty_ones_are_skipped) {
    BT::BehaviorTreeFactory factory;
    engine::ecs::ECS ecs;
    float seen = 0.f;
    factory.registerSimpleAction("ReadTime", [&](BT::TreeNode& node) {
        seen = std::as_const(node).config().blackboard->get<engine::behavior::BTContext>("bt_context").deltaTime;
        return BT::NodeStatus::SUCCESS;
    });
    // what ecs:add_behavior_tree(e) makes from Lua: no tree, no blackboard
    ecs.addComponent<engine::behavior::BehaviorTree>(ecs.createEntity());
    const auto thinker = withTree(ecs, factory, "<ReadTime/>");

    std::vector<engine::behavior::DueTree> due;
    engine::behavior::tickBehaviorTrees(ecs, 0.25f, due);
    CHECK(seen == 0.25f);

    // at its own pace; one that stands still doesn't think
    ecs.addComponent<engine::ecs::Pace>(thinker, engine::ecs::Pace{0.5f});
    engine::behavior::tickBehaviorTrees(ecs, 0.25f, due);
    CHECK(seen == 0.125f);
    ecs.getComponent<engine::ecs::Pace>(thinker).rate = 0.f;
    seen = 7.f;
    engine::behavior::tickBehaviorTrees(ecs, 0.25f, due);
    CHECK(seen == 7.f);
}
