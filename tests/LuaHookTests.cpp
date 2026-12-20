// Lua functions as C++ hooks: what a LuaAnswer says about every kind of answer, what a hook
// made by luaHook passes on and gives back, and what happens when its function fails or
// removes the hook it is called from. tests/lua/hooks.lua is their fixture.

#include "TestFramework.h"

#include <functional>
#include <optional>
#include <string>

#include <sol/sol.hpp>

#include "engine/Files/DataPath.h"
#include "engine/Scripting/LuaHook.h"
#include "engine/Scripting/ScriptManager.h"

using namespace ms;
using engine::scripting::callLua;
using engine::scripting::LuaAnswer;
using engine::scripting::luaHook;

namespace {
    // what a test hook is called with, as the game's contexts are
    struct Shot {
        float power = 0.f;
    };

    void bindShot(sol::state& lua) { lua.new_usertype<Shot>("Shot", sol::constructors<Shot()>(), "power", &Shot::power); }

    // function(shot) <body> end
    sol::protected_function made(sol::state& lua, const std::string& body) {
        return lua.load("return function(shot) " + body + " end")().get<sol::protected_function>();
    }
}

TEST(a_lua_answer_says_yes_no_or_nothing) {
    engine::scripting::ScriptManager scripts;
    struct Case {
        const char* body;
        bool ran, nothing, isTrue, isTruthy, accepted;
    };
    for (const auto& [body, ran, nothing, isTrue, isTruthy, accepted] : {
             Case{"return true", true, false, true, true, true},
             Case{"return false", true, false, false, false, false},
             Case{"", true, true, false, false, true}, // no "no" is a yes to accepted
             Case{"return nil", true, true, false, false, true},
             Case{"return 0", true, false, false, true, true}, // Lua's 0 is true
             Case{"return 'no'", true, false, false, true, true},
             Case{"error('on purpose')", false, true, false, false, false},
         }) {
        const auto answer = callLua(made(scripts.state(), body), "test answer");
        CHECK(answer.ran() == ran && answer.nothing() == nothing);
        CHECK(answer.isTrue() == isTrue && answer.isTruthy() == isTruthy && answer.accepted() == accepted);
    }
    // a call that was never made answers like a failed one
    CHECK(!LuaAnswer{}.ran() && LuaAnswer{}.nothing() && !LuaAnswer{}.accepted() && !LuaAnswer{}.isTruthy());
}

TEST(a_lua_answer_is_read_as_the_value_it_must_be) {
    engine::scripting::ScriptManager scripts;
    auto& lua = scripts.state();
    bindShot(lua);
    const auto answer = [&lua](const std::string& body) { return callLua(made(lua, body), "test value"); };
    // can_hit, on_explode: true or false
    CHECK(answer("return false").boolean() == std::optional(false));
    CHECK(answer("return true").boolean() == std::optional(true));
    CHECK(!answer("").boolean() && !answer("return 'no'").boolean() && !answer("error('x')").boolean());
    // on_damage, on_release: a finite number
    CHECK(answer("return 7.5").number() == std::optional(7.5f));
    CHECK(answer("return 3").number() == std::optional(3.f));
    CHECK(!answer("").number() && !answer("return 'lots'").number() && !answer("return true").number());
    CHECK(!answer("return 0/0").number() && !answer("return math.huge").number() && !answer("error('x')").number());
    // anything else by its type
    CHECK(answer("return 'keep'").as<std::string>() == std::optional<std::string>("keep"));
    CHECK(!answer("return {}").as<std::string>() && !answer("").as<std::string>() && !answer("error('x')").as<std::string>());
    const auto shot = answer("local s = Shot.new() s.power = 4 return s").as<Shot>();
    CHECK(shot && shot->power == 4.f);
    CHECK(!answer("return {power = 4}").as<Shot>() && !answer("return 4").as<Shot>());
    const auto list = answer("return {1, 2, 3}").as<sol::table>();
    CHECK(list && list->size() == 3);
    // only the first value counts
    CHECK(answer("return 1, 2").number() == std::optional(1.f));
}

TEST(a_hook_hands_on_its_context_and_reads_the_answer) {
    engine::scripting::ScriptManager scripts;
    auto& lua = scripts.state();
    bindShot(lua);
    Shot shot{.power = 2.f};

    // the context itself goes to Lua, so what the function changes stays
    const std::function<void(Shot&)> changes = luaHook(made(lua, "shot.power = shot.power * 10"), "test change");
    changes(shot);
    CHECK(shot.power == 20.f);

    // the answer as it is, read by one of LuaAnswer's functions
    const std::function<std::optional<float>(Shot&)> half = luaHook(made(lua, "return shot.power / 2"), "test half", &LuaAnswer::number);
    CHECK(half(shot) == std::optional(10.f));
    const std::function<bool(Shot&)> ran = luaHook(made(lua, "return false"), "test ran", &LuaAnswer::ran);
    CHECK(ran(shot)); // whatever it answered
    const std::function<bool(Shot&)> strong = luaHook(made(lua, "return shot.power > 100"), "test strong", &LuaAnswer::isTrue);
    CHECK(!strong(shot));

    // or by a function that gets the context after it
    const std::function<void(Shot&)> replaces =
        luaHook(made(lua, "return shot.power + 1"), "test replace", [](const LuaAnswer& answer, Shot& context) {
            if (const auto power = answer.number()) context.power = *power;
        });
    replaces(shot);
    CHECK(shot.power == 21.f);

    // a value is Lua's own copy, which a script may keep after the call
    const std::function<bool(Shot)> keeps = luaHook(made(lua, "kept = shot return true"), "test keep", &LuaAnswer::isTrue);
    CHECK(keeps(Shot{.power = 5.f}));
    lua.collect_garbage();
    const sol::optional<Shot> kept = lua["kept"];
    CHECK(kept && kept->power == 5.f);
}

TEST(a_failing_script_hook_is_switched_off_and_a_given_one_is_called_again) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    auto& lua = scripts.state();
    int calls = 0;
    lua.set_function("note", [&calls] { ++calls; });

    // named in a script: off after its first error, and on again once the scripts are reloaded
    const std::function<bool()> named =
        luaHook(scripts.function("tests/lua/hooks.lua", "fails_after_noting"), "test named hook", &LuaAnswer::accepted);
    const auto copy = named; // every projectile of a spell has a copy: they go off together
    CHECK(!named() && !copy() && !named());
    CHECK(calls == 1);
    scripts.reloadAll(); // F5
    CHECK(!copy());
    CHECK(calls == 2);

    // handed over by a script: asked every time
    calls = 0;
    const std::function<bool()> given = luaHook(made(lua, "note() error('on purpose')"), "test given hook", &LuaAnswer::accepted);
    CHECK(!given() && !given() && !given());
    CHECK(calls == 3);
}

TEST(a_hook_may_remove_itself_while_it_runs) {
    engine::scripting::ScriptManager scripts;
    auto& lua = scripts.state();
    bindShot(lua);
    std::function<void(Shot&)> hook;
    lua.set_function("remove_hook", [&hook] { hook = nullptr; });
    const auto install = [&](const std::string& body) {
        hook = luaHook(made(lua, body), "test hook that goes", [](const LuaAnswer& answer, Shot& context) {
            if (const auto power = answer.number()) context.power = *power;
        });
    };
    Shot shot{.power = 1.f};
    install("remove_hook() return 8");
    hook(shot);
    CHECK(!hook && shot.power == 8.f); // its answer still counts
    // and so does what has to be logged by name afterwards: a wrong answer, an error
    install("remove_hook() return 'wrong'");
    hook(shot);
    install("remove_hook() error('on purpose')");
    hook(shot);
    CHECK(!hook && shot.power == 8.f);
}