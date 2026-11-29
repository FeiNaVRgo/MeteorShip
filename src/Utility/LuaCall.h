#ifndef METEORSHIP_LUA_CALL_H
#define METEORSHIP_LUA_CALL_H

// Helpers for calling into Lua without ever throwing: a failed call is logged and
// reported as false, and the game carries on.

#include <string>
#include <string_view>
#include <unordered_set>

#include <sol/sol.hpp>

#include "Utility/Log.h"

namespace ms::scripting {
    // True the first time a key is seen. Used so a script that fails every tick
    // logs one full error instead of flooding the log.
    inline std::unordered_set<std::string>& failureKeys() {
        static std::unordered_set<std::string> failed;
        return failed;
    }

    inline bool firstFailure(const std::string_view key) {
        return failureKeys().insert(std::string(key)).second;
    }

    // after a script reload every error is new again and gets logged once more
    inline void resetFailures() {
        failureKeys().clear();
    }

    // Logs the error held by a failed result (once per `what`) and returns false.
    inline bool checkLuaResult(const sol::protected_function_result& result, const std::string_view what) {
        if (result.valid()) return true;
        const sol::error error = result;
        if (firstFailure(what)) {
            logging::error("Lua {} failed: {}", what, error.what());
        }
        return false;
    }
}

#endif //METEORSHIP_LUA_CALL_H
