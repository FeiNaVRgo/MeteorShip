#include "engine/Scripting/ScriptManager.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <random>
#include <stdexcept>
#include <utility>

#include "engine/Files/DataPath.h"
#include "engine/Core/Log.h"
#include "engine/Core/Random.h"

namespace ms::engine::scripting {
    namespace {
        bool validModuleName(const std::string& name) {
            return !name.empty() && name.front() != '.' && name.back() != '.' &&
                   name.find("..") == std::string::npos &&
                   name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.") ==
                       std::string::npos;
        }
    }

    ScriptManager::ScriptManager() {
        setUpSandbox();
        globalScope = std::make_shared<LoadedScript>();
        globalScope->path = "<globals>";
        globalScope->scope = lua.globals();
    }

    void ScriptManager::setUpSandbox() {
        // io, os, debug and package (which can load native libraries) stay closed
        lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table, sol::lib::utf8);
        // nothing may read files behind the game's back...
        lua["dofile"] = sol::lua_nil;
        lua["loadfile"] = sol::lua_nil;
        // ...or load precompiled bytecode, which can break out of the sandbox
        lua.script(R"(
            local raw_load = load
            load = function(chunk, name, mode, ...)
                if select("#", ...) > 0 then return raw_load(chunk, name, "t", ...) end
                return raw_load(chunk, name, "t")
            end
        )");
        // print goes to game.log, because the windowed build has no console
        lua.set_function("print", [](const sol::variadic_args args, sol::this_state state) {
            const sol::state_view view(state);
            const sol::protected_function toString = view["tostring"];
            std::string line;
            for (const auto& arg : args) {
                if (!line.empty()) line += '\t';
                const sol::protected_function_result text = toString(arg);
                line += text.valid() && text.get_type() == sol::type::string ? text.get<std::string>() : "?";
            }
            log::info("[lua] {}", line);
        });
        lua.set_function("require", [this](const std::string& name) { return requireModule(name); });

        // math.random and math.randomseed use the game's random source, so a run's seed
        // covers scripts too (L12). Same arguments as Lua's own.
        sol::table math = lua["math"];
        math.set_function("random", [](const sol::variadic_args args, sol::this_state state) -> sol::object {
            auto& random = core::random();
            if (args.size() == 0) {
                return sol::make_object(state, std::uniform_real_distribution<double>(0.0, 1.0)(random.engine()));
            }
            lua_Integer low = 1;
            lua_Integer high = args[0].as<lua_Integer>();
            if (args.size() >= 2) {
                low = high;
                high = args[1].as<lua_Integer>();
            }
            if (low > high) throw std::runtime_error("bad argument to 'random' (interval is empty)");
            return sol::make_object(state, random.integer<lua_Integer>(low, high));
        });
        math.set_function("randomseed", [](const sol::optional<lua_Integer> seed) {
            core::random().reseed(seed ? static_cast<std::uint64_t>(*seed) : core::Random::freshSeed());
        });
        // the nearest whole number, halves up; Lua has none. In Lua, so calling it stays cheap
        lua.script(R"(
            local floor = math.floor
            function math.round(x) return floor(x + 0.5) end
        )");
    }

    ScriptManager::RunResult ScriptManager::runFile(const std::string& relativePath, const std::string& what) {
        const auto file = files::modDataPath(relativePath);
        if (!std::filesystem::is_regular_file(file)) throw std::runtime_error(what + ": no file " + relativePath);
        sol::protected_function run;
        {
            // The load_result must be gone before the chunk runs: it pops its stack slot
            // when destroyed, which would otherwise take the chunk's return values with it
            // (require then got nil back instead of the module's table).
            sol::load_result chunk = lua.load_file(file.string(), sol::load_mode::text);
            if (!chunk.valid()) {
                const sol::error error = chunk;
                throw std::runtime_error(what + ": " + error.what());
            }
            run = chunk;
        }
        // its globals land in its own environment; reads fall back to the shared globals
        sol::environment environment(lua, sol::create, lua.globals());
        environment.set_on(run);
        return {std::move(environment), run()};
    }

    void ScriptManager::runScript(LoadedScript& script) {
        std::vector<boost::signals2::connection> connections;
        std::optional<RunResult> run;
        {
            ConnectionCapture capture(connections);
            run = runFile(script.path, "Lua script '" + script.path + "'");
        }
        if (!run->result.valid()) {
            // a half-run script must not leave its event handlers behind
            for (auto& connection : connections) connection.disconnect();
            const sol::error error = run->result;
            throw std::runtime_error("Failed to run Lua script '" + script.path + "': " + error.what());
        }
        for (auto& connection : script.connections) connection.disconnect();
        script.connections = std::move(connections);
        script.scope = std::move(run->environment);
    }

    std::shared_ptr<LoadedScript> ScriptManager::load(const std::string& path) {
        const auto key = files::normalizedDataKey(path);
        if (const auto found = scripts.find(key); found != scripts.end()) return found->second;
        if (const auto failed = failedScripts.find(key); failed != failedScripts.end()) {
            throw std::runtime_error(failed->second);
        }

        auto script = std::make_shared<LoadedScript>();
        script->path = key;
        try {
            runScript(*script);
        } catch (const std::exception& error) {
            failedScripts.emplace(key, error.what());
            throw;
        }
        scripts.emplace(key, script);
        loadOrder.push_back(script);
        return script;
    }

    LuaFunctionRef ScriptManager::function(const std::string& scriptPath, const std::string& name) {
        return {scriptPath.empty() ? globalScope : load(scriptPath), name};
    }

    sol::object ScriptManager::requireModule(const std::string& name) {
        if (!validModuleName(name)) {
            throw std::runtime_error("require: bad module name '" + name +
                                     "' (use letters, digits, _ and dots, like \"enemies.common\")");
        }
        if (const auto found = modules.find(name); found != modules.end()) return found->second;
        if (modulesLoading.contains(name)) throw std::runtime_error("require: '" + name + "' requires itself");

        std::string file = name;
        std::ranges::replace(file, '.', '/');
        std::string relative = moduleFolder.empty() ? file + ".lua" : moduleFolder + "/" + file + ".lua";

        modulesLoading.insert(name);
        struct Unmark {
            std::unordered_set<std::string>& loading;
            const std::string& name;
            ~Unmark() { loading.erase(name); }
        } unmark{modulesLoading, name};

        // a module gets its own environment too; what it returns is what require returns
        auto run = runFile(relative, "require '" + name + "'");
        if (!run.result.valid()) {
            const sol::error error = run.result;
            throw std::runtime_error("require '" + name + "': " + error.what());
        }
        sol::object value = run.result.return_count() > 0 && run.result.get_type() != sol::type::lua_nil
            ? run.result.get<sol::object>()
            : sol::make_object(lua, true);
        modules.emplace(name, value);
        return value;
    }

    sol::table ScriptManager::entityState(const ecs::Entity entity) {
        auto [found, made] = entityStates.try_emplace(entity);
        if (made) found->second = lua.create_table();
        return found->second;
    }

    void ScriptManager::forgetEntityState(const std::function<bool(ecs::Entity)>& alive) {
        std::erase_if(entityStates, [&alive](const auto& entry) { return !alive(entry.first); });
    }

    void ScriptManager::reloadAll() {
        modules.clear();
        modulesLoading.clear();
        failedScripts.clear();
        log::resetOnce();
        std::size_t failed = 0;
        for (const auto& script : loadOrder) {
            try {
                runScript(*script);
            } catch (const std::exception& error) {
                ++failed;
                log::error("{} (the old version stays active)", error.what());
            }
            // cached functions look again, and hooks that were switched off after an error come back
            ++script->version;
        }
        ++globalScope->version;
        log::info("Reloaded {} Lua scripts, {} failed", loadOrder.size() - failed, failed);
    }
}
