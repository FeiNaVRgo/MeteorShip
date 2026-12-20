#ifndef METEORSHIP_LUA_CALL_H
#define METEORSHIP_LUA_CALL_H

// Calling into Lua without ever throwing: a failed call is logged (once per `what`) and the
// game carries on. callLua gives a LuaAnswer, which says whether the call worked and what the
// function returned, so every caller reads an answer the same way:
//
//   callLua(onDeath, "body 'rock' on_death", context);                  // nothing to read
//   if (callLua(check, "unlock rule 'vex'", save).isTruthy()) ...
//   if (const auto angle = callLua(aim, what, context).number()) ...
//
// A function kept to be called again and again is a luaHook (LuaHook.h).

#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <sol/sol.hpp>

#include "engine/Core/Log.h"

namespace ms::engine::scripting {
    // Logs the error held by a failed result (once per `what`) and returns false.
    inline bool checkLuaResult(const sol::protected_function_result& result, const std::string_view what) {
        if (result.valid()) return true;
        const sol::error error = result;
        log::writeOnce<log::Level::Error>(what, "Lua {} failed: {}", what, error.what());
        return false;
    }

    // What a Lua function answered. Read it where it was asked for: it keeps `what` (the name
    // its problems are logged under) as it was passed, not a copy.
    class LuaAnswer {
        std::optional<sol::protected_function_result> result; // nullopt: it failed, or there was nothing to call
        std::string_view what;

    public:
        LuaAnswer() = default; // of a call that wasn't made: it didn't run
        LuaAnswer(sol::protected_function_result answer, const std::string_view what) : what(what) {
            if (checkLuaResult(answer, what)) result.emplace(std::move(answer));
        }

        // the call worked (a failed one is already logged)
        [[nodiscard]] bool ran() const { return result.has_value(); }

        // the type of what it returned; nil for nothing, and for a call that failed
        [[nodiscard]] sol::type type() const {
            if (!result || result->return_count() == 0) return sol::type::lua_nil;
            const auto returned = result->get_type();
            return returned == sol::type::none ? sol::type::lua_nil : returned;
        }
        [[nodiscard]] bool nothing() const { return type() == sol::type::lua_nil; }

        // ---- yes or no ----
        // it returned true itself
        [[nodiscard]] bool isTrue() const { return type() == sol::type::boolean && result->get<bool>(); }
        // as Lua's `if` sees it: anything but false and nil
        [[nodiscard]] bool isTruthy() const { return type() == sol::type::boolean ? result->get<bool>() : !nothing(); }
        // it ran and didn't return false: for a function that only answers to say no
        [[nodiscard]] bool accepted() const { return ran() && boolean().value_or(true); }

        // ---- a value; nullopt for nothing, and (logged once) for anything else ----
        [[nodiscard]] std::optional<bool> boolean() const {
            if (nothing()) return std::nullopt;
            if (type() == sol::type::boolean) return result->get<bool>();
            mustReturn("true or false or nothing");
            return std::nullopt;
        }
        // a finite number
        [[nodiscard]] std::optional<float> number() const {
            if (nothing()) return std::nullopt;
            if (type() == sol::type::number) {
                const auto number = result->get<double>();
                if (std::isfinite(number)) return static_cast<float>(number);
            }
            mustReturn("a number or nothing");
            return std::nullopt;
        }

        // What it returned when that is a T (a bound type, a string, a table...), else nullopt.
        // Nothing is logged: the caller says what it must be with mustReturn.
        template<typename T>
        [[nodiscard]] std::optional<T> as() const {
            if (nothing()) return std::nullopt;
            sol::optional<T> value = result->get<sol::optional<T>>(); // checks the type
            if (!value) return std::nullopt;
            return std::move(*value);
        }

        // logs, once per `what`, that the answer isn't what it must be
        void mustReturn(const std::string_view expected) const {
            log::writeOnce<log::Level::Warn>(std::string(what) + " answer", "{} must return {}", what, expected);
        }
    };

    // Calls the function. Arguments go to Lua as sol passes them: something the caller keeps
    // (a context) by reference, anything else as a copy.
    template<typename... Args>
    LuaAnswer callLua(const sol::protected_function& function, const std::string_view what, Args&&... args) {
        return LuaAnswer(function(std::forward<Args>(args)...), what);
    }
}

#endif //METEORSHIP_LUA_CALL_H