#include "game/Enemies/Behavior/BehaviorTreeRegistry.h"

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <behaviortree_cpp/xml_parsing.h>

#include "game/Enemies/Behavior/IsPlayerVisible.h"
#include "game/Enemies/Behavior/LuaBehaviorNode.h"
#include "game/Enemies/Behavior/MoveForward.h"
#include "game/Enemies/Behavior/MoveTowards.h"
#include "game/Enemies/Behavior/RotateTowards.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/FileIO.h"
#include "engine/Core/Log.h"

namespace ms::bt_nodes {
    namespace {
        // the value of the first `name="..."` attribute at or after `from`
        std::string attribute(const std::string& xml, const std::string_view name, const std::size_t from) {
            const auto at = xml.find(name, from);
            if (at == std::string::npos) return {};
            const auto open = xml.find_first_of("\"'", at + name.size());
            if (open == std::string::npos) return {};
            const auto close = xml.find(xml[open], open + 1);
            return close == std::string::npos ? std::string{} : xml.substr(open + 1, close - open - 1);
        }

        // main_tree_to_execute if the file names one, else its first tree
        std::string mainTreeId(const std::string& xml) {
            std::string id = attribute(xml, "main_tree_to_execute", 0);
            if (id.empty()) {
                if (const auto tree = xml.find("<BehaviorTree"); tree != std::string::npos) id = attribute(xml, "ID", tree);
            }
            return id;
        }
    }

    BehaviorTreeRegistry::BehaviorTreeRegistry(Game& game) {
        registerLuaBehaviorNodes(factory, game);
        registerNodes<IsPlayerVisible, RotateTowards, MoveForward, MoveTowards>();
    }

    const std::string& BehaviorTreeRegistry::treeId(const std::string& path) {
        const auto key = engine::utility::normalizedDataKey(path);
        if (const auto found = treeIds.find(key); found != treeIds.end()) return found->second;
        const std::string xml = engine::utility::readTextFile(engine::utility::modDataPath(key), "behavior tree " + key);

        std::string id = mainTreeId(xml);
        if (id.empty()) throw std::runtime_error(key + " has no <BehaviorTree ID=...>");
        try {
            factory.registerBehaviorTreeFromText(xml);
        } catch (const std::exception& error) {
            throw std::runtime_error("Failed to load behavior tree " + key + ": " + error.what());
        }
        if (!std::ranges::contains(factory.registeredBehaviorTrees(), id)) {
            throw std::runtime_error(key + ": tree '" + id + "' was not registered");
        }
        engine::logging::info("Behavior tree {} loaded (main tree '{}')", key, id);
        return treeIds.emplace(key, std::move(id)).first->second;
    }

    BT::Tree BehaviorTreeRegistry::createTree(const std::string& path, const BT::Blackboard::Ptr& blackboard) {
        return factory.createTree(treeId(path), blackboard);
    }

    void BehaviorTreeRegistry::forgetTrees() {
        treeIds.clear();
        factory.clearRegisteredBehaviorTrees();
    }

    void BehaviorTreeRegistry::writeNodeModels(const std::filesystem::path& file) const {
        if (!engine::utility::writeTextFile(file, BT::writeTreeNodesModelXML(factory))) {
            engine::logging::warn("Could not write {}", file.string());
        }
    }
}
