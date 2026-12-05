// Lua scripts and the "lua" action effect: where functions are found, and what happens
// when they fail. Fixtures are in tests/lua.

#include <optional>
#include <string>

#include <boost/json.hpp>

#include "TestFramework.h"
#include "game/Content/ActionTable.h"
#include "game/Scripting/HookAnswer.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Json.h"

using namespace ms;

namespace {
    constexpr auto ScriptA = "tests/lua/env_a.lua";
    constexpr auto ScriptB = "tests/lua/env_b.lua";
    constexpr auto EffectsScript = "tests/lua/effects.lua";

    // the string a function returns, or "" when it failed or isn't there
    std::string callForString(const engine::scripting::LuaFunctionRef& function) {
        const auto result = function.call("test");
        return result && result->get_type() == sol::type::string ? result->get<std::string>() : "";
    }

    // the table of {"<action>": [effects]} parsed from JSON text
    std::shared_ptr<const content::ActionTable> parseTable(const std::string& text,
                                                           const content::EffectScripts& scripts) {
        const auto value = boost::json::parse(text);
        return content::parseActionTable(engine::utility::json::Reader(value.as_object(), "test table"), scripts);
    }

    // the first effect of `action`
    const content::EffectSpec& firstEffect(const content::ActionTable& table, const std::string& action) {
        return table.find(action)->second.front();
    }

    // what describe_hit (tests/lua/effects.lua) returns through an action effect
    std::string describeHit(const content::EffectSpec& effect) {
        if (!effect.function) return "";
        const auto result = effect.function->call("test effect", 7u, 1.f, 2.f, std::string("hit"));
        return result && result->get_type() == sol::type::string ? result->get<std::string>() : "";
    }
}

TEST(scripts_with_the_same_function_name_do_not_clash) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    CHECK(callForString(scripts.function(ScriptA, "which_script")) == "a");
    CHECK(callForString(scripts.function(ScriptB, "which_script")) == "b");
    // and neither leaks into the shared globals
    CHECK(!scripts.function("", "which_script").defined());
}

TEST(a_global_defined_later_is_still_found) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    const auto function = scripts.function("", "defined_later");
    CHECK(!function.defined());
    // main.lua or the console may define it after the engine looked for it
    scripts.state().script("function defined_later() return 'here' end");
    CHECK(function.defined());
    CHECK(callForString(function) == "here");
}

TEST(a_failing_function_is_switched_off_until_reload) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    const auto function = scripts.function(ScriptA, "fails_on_purpose");
    CHECK(function.defined());
    CHECK(!function.isDisabled());
    CHECK(!function.call("test").has_value());
    CHECK(function.isDisabled());
    CHECK(!function.defined());
    // copies share the switch, as every projectile of one spell does
    const auto copy = function;
    CHECK(copy.isDisabled());

    scripts.reloadAll(); // F5
    CHECK(!function.isDisabled());
    CHECK(function.defined());
}

TEST(lua_effect_finds_its_function_in_the_named_script) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    const auto table = parseTable(R"({"hit": [{"lua": "describe_hit", "script": "tests/lua/effects.lua"}]})",
                                  {.manager = &scripts});
    const auto& effect = firstEffect(*table, "hit");
    CHECK(effect.kind == content::EffectSpec::Kind::Lua);
    CHECK(effect.script == EffectsScript);
    CHECK(describeHit(effect) == "hit 7 at 1,2");
}

TEST(lua_effect_uses_the_definitions_script_by_default) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    // what an enemy, ship or spell with "script": "tests/lua/effects.lua" gives its "effects"
    const auto table = parseTable(R"({"death": [{"lua": "describe_hit"}]})",
                                  {.manager = &scripts, .defaultScript = EffectsScript});
    CHECK(describeHit(firstEffect(*table, "death")) == "hit 7 at 1,2");
}

TEST(lua_effect_without_a_script_uses_the_globals) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    // the global doesn't exist yet: allowed, because main.lua runs after actions.json loads
    const auto table = parseTable(R"({"hit": [{"lua": "global_effect"}]})", {.manager = &scripts});
    const auto& effect = firstEffect(*table, "hit");
    CHECK(effect.script.empty());
    CHECK(effect.function && !effect.function->defined());
    scripts.state().script("function global_effect(entity, x, y, action) return action end");
    CHECK(effect.function->defined());
}

TEST(lua_effect_names_its_script_errors_when_loading) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    // a function the named script doesn't define
    CHECK_THROWS(parseTable(R"({"hit": [{"lua": "no_such_function", "script": "tests/lua/effects.lua"}]})",
                            {.manager = &scripts}));
    // a script that doesn't exist
    CHECK_THROWS(parseTable(R"({"hit": [{"lua": "describe_hit", "script": "tests/lua/missing.lua"}]})",
                            {.manager = &scripts}));
    // a script outside the game folder
    CHECK_THROWS(parseTable(R"({"hit": [{"lua": "describe_hit", "script": "../outside.lua"}]})",
                            {.manager = &scripts}));
    // where no scripts are available (look.json's "post")
    CHECK_THROWS(parseTable(R"({"hit": [{"lua": "describe_hit"}]})", {}));
    // "script" on an effect that isn't Lua is a mistake
    CHECK_THROWS(parseTable(R"({"hit": [{"shader": "hit_flash", "script": "tests/lua/effects.lua"}]})",
                            {.manager = &scripts}));
}

TEST(effects_without_lua_need_no_scripts) {
    // look.json's post effects are parsed without a ScriptManager
    const auto table = parseTable(R"({"hit": [{"shader": "hit_flash", "duration": 0.1}]})", {});
    const auto& effect = firstEffect(*table, "hit");
    CHECK(effect.kind == content::EffectSpec::Kind::Shader);
    CHECK(effect.name == "hit_flash");
    CHECK(!effect.function);
}

TEST(on_collision_answers_keep_destroy_or_nothing) {
    engine::scripting::ScriptManager scripts;
    auto& lua = scripts.state();
    const auto answer = [&lua](const std::string& body) {
        const sol::protected_function function = lua.load("return function() " + body + " end")().get<sol::protected_function>();
        return scripting::collisionAnswer(function(), "test hook");
    };
    CHECK(answer("return 'keep'") == std::optional(true));
    CHECK(answer("return 'destroy'") == std::optional(false));
    // no answer: the spell's piercing / penetrating stats decide
    CHECK(!answer("").has_value());
    CHECK(!answer("return nil").has_value());
    // anything else is logged and ignored, and so is a hook that failed
    CHECK(!answer("return 'bounce'").has_value());
    CHECK(!answer("return true").has_value());
    CHECK(!answer("error('on purpose')").has_value());
}

TEST(require_returns_what_the_module_returns) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    // scripts/lua/turrets/targeting.lua returns a table of its functions
    CHECK(callForString(scripts.function("tests/lua/uses_module.lua", "module_kind")) == "table");
    CHECK(callForString(scripts.function("tests/lua/uses_module.lua", "has_borrowed")) == "function");
}

TEST(entity_state_is_kept_per_entity_until_it_is_gone) {
    engine::scripting::ScriptManager scripts;
    auto first = scripts.entityState(1);
    first["heading"] = 2.5;
    // the same table comes back for the same entity, another for another entity
    CHECK(scripts.entityState(1).get<double>("heading") == 2.5);
    CHECK(!scripts.entityState(2)["heading"].valid());
    CHECK(scripts.entityStateCount() == 2);

    // the sweep after each step drops the tables of removed entities only
    scripts.forgetEntityState([](const engine::ecs::Entity entity) { return entity == 2; });
    CHECK(scripts.entityStateCount() == 1);
    CHECK(!scripts.entityState(1)["heading"].valid()); // a fresh table
}

TEST(hook_answers_for_can_hit_on_damage_and_on_explode) {
    engine::scripting::ScriptManager scripts;
    auto& lua = scripts.state();
    const auto run = [&lua](const std::string& body) {
        const sol::protected_function function = lua.load("return function() " + body + " end")().get<sol::protected_function>();
        return function();
    };
    // can_hit / on_explode: true or false
    CHECK(scripting::booleanAnswer(run("return false"), "test") == std::optional(false));
    CHECK(scripting::booleanAnswer(run("return true"), "test") == std::optional(true));
    CHECK(!scripting::booleanAnswer(run(""), "test").has_value());
    CHECK(!scripting::booleanAnswer(run("return 'no'"), "test").has_value());
    // on_damage: a number
    CHECK(scripting::numberAnswer(run("return 7.5"), "test") == std::optional(7.5f));
    CHECK(!scripting::numberAnswer(run(""), "test").has_value());
    CHECK(!scripting::numberAnswer(run("return 'lots'"), "test").has_value());
    CHECK(!scripting::numberAnswer(run("return 0/0"), "test").has_value());
}
