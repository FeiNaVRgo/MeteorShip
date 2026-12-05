#ifndef METEORSHIP_LUA_CALL_H
#define METEORSHIP_LUA_CALL_H

// Calling into Lua without ever throwing: a failed call is logged (once per `what`)
// and reported as false, and the game carries on.

#include <string_view>

#include <sol/sol.hpp>

#include "engine/Utility/Log.h"

namespace ms::engine::scripting {
    // Logs the error held by a failed result (once per `what`) and returns false.
    inline bool checkLuaResult(const sol::protected_function_result& result, const std::string_view what) {
        if (result.valid()) return true;
        const sol::error error = result;
        logging::writeOnce<logging::Level::Error>(what, "Lua {} failed: {}", what, error.what());
        return false;
    }

    // Calls a Lua function through checkLuaResult; false (and logged) when it fails.
    template<typename... Args>
    bool callChecked(const sol::protected_function& function, const std::string_view what, Args&&... args) {
        return checkLuaResult(function(std::forward<Args>(args)...), what);
    }
}

#endif //METEORSHIP_LUA_CALL_H
