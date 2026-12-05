#include "BehaviorTreeRegistry.h"

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <behaviortree_cpp/xml_parsing.h>

#include "BTNodes/IsPlayerVisible.h"
#include "BTNodes/LuaBehaviorNode.h"
#include "BTNodes/MoveForward.h"
#include "BTNodes/MoveTowards.h"
#include "BTNodes/RotateTowards.h"
#include "Utility/DataPath.h"
#include "Utility/FileIO.h"
#include "Utility/Log.h"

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
        const auto key = utility::normalizedDataKey(path);
        if (const auto found = treeIds.find(key); found != treeIds.end()) return found->second;
        const std::string xml = utility::readTextFile(utility::modDataPath(key), "behavior tree " + key);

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
        logging::info("Behavior tree {} loaded (main tree '{}')", key, id);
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
        if (!utility::writeTextFile(file, BT::writeTreeNodesModelXML(factory))) {
            logging::warn("Could not write {}", file.string());
        }
    }
}
