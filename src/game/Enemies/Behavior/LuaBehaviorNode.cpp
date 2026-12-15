#include "game/Enemies/Behavior/LuaBehaviorNode.h"

#include <boost/json.hpp>
#include <sol/sol.hpp>

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

#include "game/Enemies/Behavior/EnemyContext.h"
#include "engine/ECS/World.h"
#include "game/Game.h"
#include "engine/Core/Log.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaJson.h"
#include "engine/Scripting/LuaScripts.h"
#include "engine/Scripting/ScriptManager.h"

namespace ms::enemies::behavior {
    namespace {
        sol::table parseJsonParameters(sol::state& lua, const std::string& jsonString) {
            const auto parameters = boost::json::parse(jsonString);
            if (!parameters.is_object()) {
                throw std::runtime_error("Lua behavior parameters must be a JSON object.");
            }
            return engine::scripting::toLua(lua, parameters).as<sol::table>();
        }

        sol::table getParameters(sol::state& lua, const std::string& blackboardParams,
                                 const std::string& portParams) {
            // Start with entity-level parameters from the blackboard
            sol::table result = parseJsonParameters(lua, blackboardParams);
            // If the XML port also specifies parameters, merge them in (override)
            if (!portParams.empty() && portParams != "json:{}") {
                constexpr std::string_view prefix = "json:";
                const std::string_view jsonText = portParams.starts_with(prefix)
                    ? std::string_view(portParams).substr(prefix.size())
                    : std::string_view(portParams);
                const auto overrides = boost::json::parse(jsonText);
                if (overrides.is_object()) {
                    sol::table overrideTable = engine::scripting::toLua(lua, overrides).as<sol::table>();
                    for (auto& [key, value] : overrideTable) {
                        result[key] = value;
                    }
                }
            }
            return result;
        }

        // Converts a Lua action's return value. Anything other than one of the three
        // status strings is reported and treated as FAILURE.
        BT::NodeStatus luaStatus(const sol::protected_function_result& result,
                                 const std::string& functionName) {
            if (!engine::scripting::checkLuaResult(result, "behavior function '" + functionName + "'")) {
                return BT::NodeStatus::FAILURE;
            }
            if (result.get_type() == sol::type::string) {
                const std::string status = result.get<std::string>();
                if (status == "SUCCESS") return BT::NodeStatus::SUCCESS;
                if (status == "FAILURE") return BT::NodeStatus::FAILURE;
                if (status == "RUNNING") return BT::NodeStatus::RUNNING;
            }
            engine::log::writeOnce<engine::log::Level::Error>("status:" + functionName,
                                                      "Lua behavior function '{}' must return \"SUCCESS\", \"FAILURE\" or \"RUNNING\"",
                                                      functionName);
            return BT::NodeStatus::FAILURE;
        }

        // Logs a failure of a behavior node once per node kind + function, then stays quiet.
        BT::NodeStatus reportNodeFailure(const std::string_view node, const std::string& functionName,
                                         const std::string_view message) {
            engine::log::writeOnce<engine::log::Level::Error>(std::string(node) + ":" + functionName + ":" + std::string(message),
                                                      "{} '{}': {}", node, functionName, message);
            return BT::NodeStatus::FAILURE;
        }

        // What a Lua node keeps between ticks (M7). Each enemy's tree has its own
        // nodes, so this is per entity: the function is looked up once (and again
        // only after F5), the parameters are parsed once, and the context table is
        // made once and only has its changed fields written each tick.
        // the ports both Lua node kinds read
        BT::PortsList luaNodePorts() {
            return {
                BT::InputPort<EnemyContext>(engine::behavior::ContextKey),
                BT::InputPort<std::string>("bt_parameters"),
                BT::InputPort<std::string>("script"),
                BT::InputPort<std::string>("function"),
                BT::InputPort<std::string>("parameters", "json:{}"),
            };
        }

        class LuaNodeState {
            Game& game;
            const char* kind;
            bool portsRead = false;
            std::string scriptPath;
            std::string functionName = "<no function>";
            engine::scripting::LuaFunctionRef function;
            std::string parametersFrom; // the bt_parameters text the table was built from
            std::string portParameters;
            std::optional<sol::table> parameters;
            std::optional<sol::table> context;
            engine::World* contextWorld = nullptr;
            std::optional<engine::ecs::Entity> contextEntity;
            std::optional<engine::ecs::Entity> contextPlayer;
            bool playerWritten = false;

        public:
            LuaNodeState(Game& game, const char* kind) : game(game), kind(kind) {}

            [[nodiscard]] const std::string& name() const { return functionName; }

            BT::NodeStatus fail(const std::string_view message) const {
                return reportNodeFailure(kind, functionName, message);
            }

            // Calls the function with (context, parameters). Returns nullopt after
            // reporting a failure.
            std::optional<sol::protected_function_result> call(const BT::TreeNode& node) {
                if (!portsRead) {
                    // script, function and parameters are fixed in the XML
                    const auto script = node.getInput<std::string>("script");
                    const auto name = node.getInput<std::string>("function");
                    const auto ports = node.getInput<std::string>("parameters");
                    if (!script || !name || !ports) {
                        fail("missing a required input port");
                        return std::nullopt;
                    }
                    scriptPath = script.value();
                    functionName = name.value();
                    portParameters = ports.value();
                    portsRead = true;
                }
                const auto btContext = node.getInput<EnemyContext>(engine::behavior::ContextKey);
                const auto btParameters = node.getInput<std::string>("bt_parameters");
                if (!btContext || !btParameters) {
                    fail("missing a required input port");
                    return std::nullopt;
                }

                // a script that failed to load is not read again until F5
                if (function.empty()) function = game.getScripts().function(scriptPath, functionName);
                auto* luaFunction = function.get();
                if (!luaFunction) {
                    fail("is not defined in " + scriptPath);
                    return std::nullopt;
                }

                auto& lua = game.getScripts().state();
                if (!parameters || parametersFrom != btParameters.value()) {
                    parameters = getParameters(lua, btParameters.value(), portParameters);
                    parametersFrom = btParameters.value();
                }

                const auto world = btContext->world.lock();
                if (!world) {
                    fail("has no live world");
                    return std::nullopt;
                }
                if (!context) context = lua.create_table();
                auto& table = *context;
                // userdata is only made again when the value really changed
                if (contextWorld != world.get()) {
                    table["world"] = world.get();
                    contextWorld = world.get();
                }
                if (contextEntity != btContext->entity) {
                    table["entity"] = btContext->entity;
                    contextEntity = btContext->entity;
                }
                if (!playerWritten || contextPlayer != btContext->playerEntity) {
                    if (btContext->playerEntity) table["player_entity"] = *btContext->playerEntity;
                    else table["player_entity"] = sol::lua_nil;
                    contextPlayer = btContext->playerEntity;
                    playerWritten = true;
                }
                table["delta_time"] = btContext->deltaTime;
                return (*luaFunction)(table, *parameters);
            }
        };

        class LuaAction final : public BT::StatefulActionNode {
            LuaNodeState state;

        public:
            LuaAction(const std::string& name, const BT::NodeConfig& config, Game& game)
                : BT::StatefulActionNode(name, config), state(game, "LuaAction") {}

            static BT::PortsList providedPorts() { return luaNodePorts(); }

            BT::NodeStatus run() {
                try {
                    const auto result = state.call(*this);
                    if (!result) return BT::NodeStatus::FAILURE;
                    return luaStatus(*result, state.name());
                } catch (const std::exception& error) {
                    return state.fail(error.what());
                }
            }

            BT::NodeStatus onStart() override { return run(); }
            BT::NodeStatus onRunning() override { return run(); }
            void onHalted() override {}
        };

        class LuaCondition final : public BT::ConditionNode {
            LuaNodeState state;

        public:
            LuaCondition(const std::string& name, const BT::NodeConfig& config, Game& game)
                : BT::ConditionNode(name, config), state(game, "LuaCondition") {}

            static BT::PortsList providedPorts() { return luaNodePorts(); }

            BT::NodeStatus tick() override {
                try {
                    const auto result = state.call(*this);
                    if (!result) return BT::NodeStatus::FAILURE;
                    if (!engine::scripting::checkLuaResult(*result, "condition '" + state.name() + "'")) {
                        return BT::NodeStatus::FAILURE;
                    }
                    if (result->get_type() != sol::type::boolean) {
                        return state.fail("must return true or false");
                    }
                    return result->get<bool>() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
                } catch (const std::exception& error) {
                    return state.fail(error.what());
                }
            }
        };
    }

    void registerLuaBehaviorNodes(BT::BehaviorTreeFactory& factory, Game& game) {
        factory.registerBuilder<LuaAction>(
            "LuaAction", [&game](const std::string& name, const BT::NodeConfig& config) {
                return std::make_unique<LuaAction>(name, config, game);
            });
        factory.registerBuilder<LuaCondition>(
            "LuaCondition", [&game](const std::string& name, const BT::NodeConfig& config) {
                return std::make_unique<LuaCondition>(name, config, game);
            });
    }
}
