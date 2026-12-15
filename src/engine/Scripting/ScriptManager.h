#ifndef METEORSHIP_SCRIPTMANAGER_H
#define METEORSHIP_SCRIPTMANAGER_H

// Owns the Lua state and every script and module run in it. Scripts run sandboxed
// (no io/os/debug/package, text chunks only), each in an environment of its own, and
// are cached by path, so loading the same script twice touches the disk once.

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <sol/sol.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Scripting/LuaScripts.h"

namespace ms::engine::scripting {
    class ScriptManager {
        // the state is declared first, so the Lua objects below go before it closes
        sol::state lua;
        // every script that has been run, by its normalized path, and in load order
        // (reloadAll runs them again in the same order)
        std::unordered_map<std::string, std::shared_ptr<LoadedScript>> scripts;
        std::vector<std::shared_ptr<LoadedScript>> loadOrder;
        // scripts that failed to load, with the error; not retried (and so not read
        // from disk again every tick) until reloadAll
        std::unordered_map<std::string, std::string> failedScripts;
        // functions looked up without a script fall back to the shared globals
        std::shared_ptr<LoadedScript> globalScope;
        // require()d modules by name; cleared by reloadAll
        std::unordered_map<std::string, sol::object> modules;
        std::unordered_set<std::string> modulesLoading;
        // ecs:state(entity) tables, until the entity is gone; F5 keeps them (they are data)
        std::unordered_map<ecs::Entity, sol::table> entityStates;

        void setUpSandbox();
        // runs the file into a fresh environment; throws "<what>: <error>" on failure
        struct RunResult {
            sol::environment environment;
            sol::protected_function_result result;
        };
        RunResult runFile(const std::string& relativePath, const std::string& what);
        // runs the script's file and swaps the new environment in on success
        void runScript(LoadedScript& script);
        // require("name"): <moduleFolder>/name.lua (dots become folders), run once
        sol::object requireModule(const std::string& name);
        std::string moduleFolder = "scripts/lua";

    public:
        ScriptManager();
        ScriptManager(const ScriptManager&) = delete;
        ScriptManager& operator=(const ScriptManager&) = delete;

        [[nodiscard]] sol::state& state() { return lua; }

        // the folder under the data folder that require("a.b") reads a/b.lua from
        // ("scripts/lua" unless set)
        void setModuleFolder(std::string folder) { moduleFolder = std::move(folder); }
        [[nodiscard]] const std::string& getModuleFolder() const { return moduleFolder; }

        // Runs a script (a path relative to the data folder) into its own environment,
        // once. Later calls return the same script without touching the disk.
        // Throws std::runtime_error if the script is missing or fails.
        std::shared_ptr<LoadedScript> load(const std::string& path);

        // A function defined by a script, or by the shared globals when scriptPath is
        // empty. Loads the script if needed (and throws if that fails); check
        // defined() on the result to see whether the function exists.
        LuaFunctionRef function(const std::string& scriptPath, const std::string& name);

        // F5: runs every loaded script again. A script that fails keeps its old version.
        void reloadAll();

        // The Lua table kept for this entity (ecs:state), made on first use. Every
        // script sees the same table, so name keys after what they are for.
        sol::table entityState(ecs::Entity entity);
        // Drops the tables of entities for which `alive` says false. Entity handles are
        // never reused, so a stale table can't reach a new entity; this only frees them.
        void forgetEntityState(const std::function<bool(ecs::Entity)>& alive);
        [[nodiscard]] std::size_t entityStateCount() const { return entityStates.size(); }
    };
}

#endif //METEORSHIP_SCRIPTMANAGER_H
