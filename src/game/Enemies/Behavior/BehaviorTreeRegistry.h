#ifndef METEORSHIP_BEHAVIORTREEREGISTRY_H
#define METEORSHIP_BEHAVIORTREEREGISTRY_H

// The behavior tree factory with every node type the game provides, and the tree
// files it has parsed. Each file is parsed once; every enemy builds its own tree
// from the registered one (L11).

#include <filesystem>
#include <string>
#include <unordered_map>

#include <behaviortree_cpp/blackboard.h>
#include <behaviortree_cpp/bt_factory.h>

#include "engine/Core/Reflection.h"

namespace ms {
    class Game;
}

namespace ms::enemies::behavior {
    class BehaviorTreeRegistry {
        BT::BehaviorTreeFactory factory;
        BT::Blackboard::Ptr globalBlackboard = BT::Blackboard::create();
        // behavior tree file -> the ID of its main tree
        std::unordered_map<std::string, std::string> treeIds;

    public:
        // registers the C++ and Lua node types
        explicit BehaviorTreeRegistry(Game& game);

        // Registers node types under their C++ names: registerNodes<MoveForward, ...>()
        // makes <MoveForward/> available in tree files.
        template<typename... Nodes>
        void registerNodes() {
            (factory.registerNodeType<Nodes>(std::string(engine::core::typeIdentifier<Nodes>())), ...);
        }

        // Parses a behavior tree file the first time it is asked for and registers its
        // trees; returns the ID of its main tree.
        const std::string& treeId(const std::string& path);

        // a fresh tree from the file's main tree, reading and writing `blackboard`
        BT::Tree createTree(const std::string& path, const BT::Blackboard::Ptr& blackboard);

        // F5: trees are parsed again on the next spawn; running trees keep their nodes
        void forgetTrees();

        // node models for Groot, as XML
        void writeNodeModels(const std::filesystem::path& file) const;

        [[nodiscard]] const BT::Blackboard::Ptr& getGlobalBlackboard() const { return globalBlackboard; }
        [[nodiscard]] BT::BehaviorTreeFactory& getFactory() { return factory; }
    };
}

#endif //METEORSHIP_BEHAVIORTREEREGISTRY_H
