#ifndef METEORSHIP_LUA_SCRIPTS_H
#define METEORSHIP_LUA_SCRIPTS_H

// Scripts run in an environment of their own, so two mods can both define on_update
// without clashing. Engine code that calls a script function holds a LuaFunctionRef:
// it finds the function once and looks it up again only after F5 reloads the scripts.
// luaHook (LuaHook.h) makes a C++ hook from one.

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <sol/sol.hpp>

#include "engine/Scripting/LuaCall.h"
#include "engine/Core/Log.h"

namespace ms::engine::scripting {
    struct LoadedScript {
        // the path as the definitions name it, relative to the data folder
        std::string path;
        // where the script's globals live; reads fall back to the shared globals.
        // For the "globals" pseudo script this is the globals table itself.
        sol::table scope;
        // bumped by every reload, so cached functions know to look again
        unsigned version = 0;
        // event handlers the script registered while it ran; dropped when it reloads
        std::vector<boost::signals2::connection> connections;
    };

    // While a script runs, the event handlers it registers are collected here.
    inline std::vector<boost::signals2::connection>*& connectionSink() {
        static std::vector<boost::signals2::connection>* sink = nullptr;
        return sink;
    }

    inline void trackConnection(const boost::signals2::connection& connection) {
        if (auto* sink = connectionSink()) sink->push_back(connection);
    }

    // Collects connections for one script run and puts the previous collector back after.
    class ConnectionCapture {
        std::vector<boost::signals2::connection>* previous;

    public:
        explicit ConnectionCapture(std::vector<boost::signals2::connection>& into)
            : previous(connectionSink()) {
            connectionSink() = &into;
        }
        ~ConnectionCapture() { connectionSink() = previous; }
        ConnectionCapture(const ConnectionCapture&) = delete;
        ConnectionCapture& operator=(const ConnectionCapture&) = delete;
    };

    // A named function inside one script. Copies share one cache, so every projectile
    // copied from a spell sees the same lookup and the same "disabled after an error".
    class LuaFunctionRef {
        struct Cache {
            std::shared_ptr<LoadedScript> script;
            std::string name;
            sol::protected_function function;
            unsigned version = 0;
            bool resolved = false;
            bool disabled = false;
        };
        std::shared_ptr<Cache> cache;

    public:
        LuaFunctionRef() = default;
        LuaFunctionRef(std::shared_ptr<LoadedScript> script, std::string name)
            : cache(std::make_shared<Cache>()) {
            cache->script = std::move(script);
            cache->name = std::move(name);
        }

        [[nodiscard]] bool empty() const { return !cache || !cache->script; }
        [[nodiscard]] const std::string& name() const {
            static const std::string none;
            return cache ? cache->name : none;
        }
        [[nodiscard]] const std::string& scriptPath() const {
            static const std::string none;
            return cache && cache->script ? cache->script->path : none;
        }

        // The function as the script defines it now, or nullptr if it doesn't define
        // one (or it failed and was disabled; a reload switches it back on). A function
        // that isn't there is looked for again on the next call, so a global defined
        // later (by main.lua or the console) is still found; a found one is kept until
        // the next reload.
        sol::protected_function* get() const {
            if (empty()) return nullptr;
            auto& state = *cache;
            if (state.version != state.script->version) {
                state.version = state.script->version;
                state.resolved = false;
                state.disabled = false;
            }
            if (!state.resolved) {
                const sol::object object = state.script->scope.get<sol::object>(state.name);
                state.function = object.valid() && object.get_type() == sol::type::function
                    ? object.as<sol::protected_function>()
                    : sol::protected_function{};
                state.resolved = state.function.valid();
            }
            if (state.disabled || !state.function.valid()) return nullptr;
            return &state.function;
        }

        [[nodiscard]] bool defined() const { return get() != nullptr; }

        // true after a call failed, until the scripts are reloaded
        [[nodiscard]] bool isDisabled() const {
            (void)get(); // a reload switches it back on
            return cache && cache->disabled;
        }

        // stop calling it until the scripts are reloaded
        void disable() const {
            if (cache) cache->disabled = true;
        }

        // Calls the function. A call that fails is logged once (as `what`) and the
        // function is switched off until the scripts are reloaded. The answer says it didn't
        // run when it failed or isn't defined.
        template<typename... Args>
        LuaAnswer call(const std::string_view what, Args&&... args) const {
            auto* function = get();
            if (!function) return {};
            auto answer = callLua(*function, what, std::forward<Args>(args)...);
            if (!answer.ran()) {
                disable();
                log::writeOnce<log::Level::Warn>(std::string(what) + " disabled",
                                                 "{} disabled after its first error (F5 reloads the scripts)", what);
            }
            return answer;
        }
    };
}

#endif //METEORSHIP_LUA_SCRIPTS_H
