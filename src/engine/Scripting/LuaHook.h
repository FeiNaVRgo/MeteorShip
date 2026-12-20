#ifndef METEORSHIP_LUA_HOOK_H
#define METEORSHIP_LUA_HOOK_H

// A Lua function as a C++ hook (a std::function). luaHook makes one from the function, the
// name its problems are logged under, and how its answer is read:
//
//   hooks.onDeath     = luaHook(function, "enemy hook on_death");       // answers nothing
//   player.controller = luaHook(function, what, &LuaAnswer::ran);       // an answer as it is
//   turret.spread     = luaHook(function, what, &LuaAnswer::number);
//   onDamage.hook     = luaHook(function, what, [](const LuaAnswer& answer, DamageContext& context) {
//       if (const auto amount = answer.number()) context.amount = *amount;
//   });
//
// The function is either of
//   LuaFunctionRef             one a definition file names in its script: after an error it is
//                              switched off until F5, and F5 finds its new version
//   sol::protected_function    one a script handed over: after an error it is called again
//
// The read function gets the answer, and after it what the hook was called with if it takes
// that; what it returns is what the hook returns. It runs for a failed call too
// (LuaAnswer::ran says so), so the hook always has something to give back.

#include <concepts>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <sol/sol.hpp>

#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaScripts.h"

namespace ms::engine::scripting {
    template<typename... Args>
    LuaAnswer callLua(const LuaFunctionRef& function, const std::string_view what, Args&&... args) {
        return function.call(what, std::forward<Args>(args)...);
    }

    // reads nothing
    struct IgnoreAnswer {
        void operator()(const LuaAnswer&) const {}
    };

    template<typename Function, typename Read = IgnoreAnswer>
    [[nodiscard]] auto luaHook(Function function, std::string what, Read read = {}) {
        struct Hook {
            Function function;
            std::string what;
            Read read;
        };
        // Shared, so a copy (every projectile has its spell's hooks) costs no more than a pointer.
        return [shared = std::make_shared<const Hook>(std::move(function), std::move(what), std::move(read))]
            <typename... Args>(Args&&... args) {
            const auto hook = shared; // the function may remove the very hook it is called from
            const LuaAnswer answer = callLua(hook->function, hook->what, std::forward<Args>(args)...);
            if constexpr (std::invocable<const Read&, const LuaAnswer&, Args&...>) {
                return std::invoke(hook->read, answer, args...);
            } else {
                return std::invoke(hook->read, answer);
            }
        };
    }
}

#endif //METEORSHIP_LUA_HOOK_H