// Values whose C++ destructor does nothing reach Lua without a finalizer
// (src/engine/Scripting/lua_finalizers.h): a finalizer keeps garbage alive for an extra
// collection cycle and made the collector stall a fight for up to 44 ms (2026-12-10).
// Types that need their destructor keep it.

#include <functional>
#include <optional>
#include <string>

#include <sol/sol.hpp>

#include "TestFramework.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/ComponentMark.h"
#include "engine/Scripting/LuaComponent.h"
#include "engine/Scripting/LuaComponents.h"
#include "engine/Scripting/lua_component_refs.h"
#include "engine/Scripting/lua_sfml_bindings.h"

using namespace ms;

namespace {
    void lua_pen_helpers(engine::scripting::LuaComponent& type);

    struct MS_COMPONENT Ink {
        float level = 1.f;
    };

    // a part Lua may keep: a plain usertype
    struct Cartridge {
        float level = 1.f;
    };

    struct MS_COMPONENT_WITH(.lua = &lua_pen_helpers) Pen {
        std::optional<Cartridge> cartridge;
    };

    // a component whose destructor has work to do
    struct MS_COMPONENT Label {
        std::string text = "label";
    };

    void lua_pen_helpers(engine::scripting::LuaComponent& type) {
        type.reference_method("cartridge", [](const engine::scripting::ComponentRef<Pen>& ref) {
            return engine::scripting::partOf<Cartridge>(
                ref, [](Pen& pen) { return pen.cartridge ? &*pen.cartridge : nullptr; }, "pen cartridge");
        });
    }

    // runs the chunk and returns its number, or -1 when it failed or returned something else
    double number(sol::state& lua, const std::string& code) {
        auto result = lua.safe_script(code, sol::script_pass_on_error);
        if (!result.valid()) return -1.0;
        const auto value = result.get<sol::object>();
        return value.get_type() == sol::type::number ? value.as<double>() : -1.0;
    }

    bool truthy(sol::state& lua, const std::string& code) {
        auto result = lua.safe_script(code, sol::script_pass_on_error);
        return result.valid() && result.get<sol::object>().get_type() == sol::type::boolean && result.get<bool>();
    }

    // KB still held after making `count` throwaway values with `make` and collecting once
    constexpr const char* HeldAfterOneCollect = R"(
        collectgarbage("collect")
        local before = collectgarbage("count")
        for i = 1, 50000 do local value = make(i) end
        collectgarbage("collect")
        return collectgarbage("count") - before)";
}

TEST(lua_sfml_values_have_no_finalizer) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    engine::scripting::lua_sfml_bind(lua);
    CHECK(truthy(lua, "return rawget(getmetatable(sf.Vector2f(1, 2)), '__gc') == nil"));
    CHECK(truthy(lua, "return rawget(getmetatable(sf.Vector2i(1, 2)), '__gc') == nil"));
    CHECK(truthy(lua, "return rawget(getmetatable(sf.Color(1, 2, 3)), '__gc') == nil"));
    CHECK(truthy(lua, "return rawget(getmetatable(sf.degrees(90)), '__gc') == nil"));
    // the operators and methods added after the type was made still work
    CHECK(number(lua, "return (sf.Vector2f(1, 2) + sf.Vector2f(3, 4)).y") == 6.0);
    CHECK(number(lua, "return sf.Vector2f(3, 4):length()") == 5.0);
}

TEST(lua_throwaway_vectors_are_freed_by_one_collection) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    engine::scripting::lua_sfml_bind(lua);
    lua.safe_script("function make(i) return sf.Vector2f(i, i) end");
    // 50000 vectors are a few MB, and none of it is still held after one collection
    CHECK(number(lua, HeldAfterOneCollect) < 100.0);
    // with a finalizer back on the type, the same vectors outlive that collection
    lua.safe_script("rawset(getmetatable(sf.Vector2f(0, 0)), '__gc', function() end)");
    CHECK(number(lua, HeldAfterOneCollect) > 1000.0);
}

TEST(lua_component_refs_have_no_finalizer_but_part_refs_keep_theirs) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    engine::ecs::ECS ecs;
    lua.new_usertype<Cartridge>("Cartridge", sol::constructors<sol::types<>>(), "level", &Cartridge::level);
    engine::scripting::bind_part_ref<Cartridge>(lua, "cartridge");
    auto ecsType = lua.new_usertype<engine::ecs::ECS>("ECS", sol::no_constructor);
    engine::scripting::lua_components_bind(lua, ecsType);
    const auto entity = ecs.createEntity();
    ecs.addComponent<Ink>(entity);
    ecs.addComponent<Pen>(entity, Pen{.cartridge = Cartridge{}});
    ecs.addComponent<Label>(entity);
    lua["ecs"] = &ecs;
    lua["e"] = entity;

    CHECK(truthy(lua, "return rawget(getmetatable(ecs:get_ink(e)), '__gc') == nil"));
    CHECK(number(lua, "return ecs:get_ink(e).level") == 1.0);
    lua.safe_script("function make(i) return ecs:get_ink(e) end");
    CHECK(number(lua, HeldAfterOneCollect) < 100.0);
    // a value of a trivially destructible component needs no finalizer either; one
    // holding a string does
    CHECK(truthy(lua, "return rawget(getmetatable(Ink.new()), '__gc') == nil"));
    CHECK(truthy(lua, "return rawget(getmetatable(Label.new()), '__gc') ~= nil"));
    CHECK(truthy(lua, "return Label.new().text == 'label'"));
    // a part ref holds a std::function and a string: its destructor has work to do
    CHECK(truthy(lua, "return rawget(getmetatable(ecs:get_pen(e):cartridge()), '__gc') ~= nil"));
    CHECK(number(lua, "return ecs:get_pen(e):cartridge().level") == 1.0);
}
