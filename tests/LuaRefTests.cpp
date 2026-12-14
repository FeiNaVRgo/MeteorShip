// What Lua gets for components (src/engine/Scripting/LuaComponents.h) and their parts
// (lua_component_refs.h): marking a struct is all it takes; add_ keeps what is there
// (ECS audit, ECS5), and nothing Lua keeps points into a pool (ECS6). Test components
// stand in for the game's.

#include <cstdint>
#include <optional>
#include <string>
#include <tuple>

#include <SFML/Graphics/Color.hpp>
#include <sol/sol.hpp>

#include "TestFramework.h"
#include "engine/ECS/ComponentInfo.h"
#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/ECS.h"
#include "engine/Scripting/LuaComponent.h"
#include "engine/Scripting/LuaComponents.h"
#include "engine/Scripting/lua_component_refs.h"

using namespace ms;

namespace {
    void lua_paint_helpers(engine::scripting::LuaComponent& type);
    void lua_brush_helpers(engine::scripting::LuaComponent& type);

    struct MS_COMPONENT_WITH(.methods = true, .lua = &lua_paint_helpers) Paint {
        sf::Color color{1, 2, 3};
        float width = 1.f;
        MS_LUA_HIDDEN int secret = 42;

        [[nodiscard]] float doubled() const { return width * 2.f; }
        void grow(const float by) { width += by; }
    };

    // a part Lua may keep: not a component, a plain usertype
    struct Bristles {
        float stiffness = 1.f;
    };

    // a component with a part Lua may keep
    struct MS_COMPONENT_WITH(.lua = &lua_brush_helpers) Brush {
        std::optional<Bristles> head;
        int uses = 0;
    };

    // a component with a field written as in C++
    struct MS_COMPONENT_WITH(.lua_name = "nib", .lua_type = "NibComponent", .fields = LuaFields::AsWritten) Nib {
        float inkLeft = 3.f;
    };

    // a component only Lua uses: no C++ code here touches its pool, MS_USE_COMPONENT registers it
    struct MS_COMPONENT Stamp {
        int mark = 7;
    };
    MS_USE_COMPONENT(Stamp);

    // a marked component nothing uses, so it is never registered
    struct MS_COMPONENT Smudge {
        int size = 1;
    };

    void lua_paint_helpers(engine::scripting::LuaComponent& type) {
        // a method handing back a reference into the component
        type.method("color_ref", [](Paint& paint) -> sf::Color& { return paint.color; });
        // a method with arguments and two results
        type.method("widen", [](Paint& paint, const float by, const float times) {
            paint.width = (paint.width + by) * times;
            return std::make_tuple(paint.width, paint.color.r);
        });
        type.property("area", [](const Paint& paint) { return paint.width * paint.width; });
        type.function("wide", [](const float width) { return Paint{.width = width}; });
    }

    void lua_brush_helpers(engine::scripting::LuaComponent& type) {
        type.reference_method("head", [](const engine::scripting::ComponentRef<Brush>& ref)
            -> std::optional<engine::scripting::PartRef<Bristles>> {
            if (!ref.get().head) return std::nullopt;
            return engine::scripting::partOf<Bristles>(
                ref, [](Brush& brush) { return brush.head ? &*brush.head : nullptr; }, "brush head");
        });
    }

    struct LuaWorld {
        sol::state lua;
        engine::ecs::ECS ecs;

        LuaWorld() {
            lua.open_libraries(sol::lib::base);
            lua.new_usertype<sf::Color>("Color", sol::no_constructor,
                "r", &sf::Color::r, "g", &sf::Color::g, "b", &sf::Color::b);
            lua["rgb"] = [](const int r, const int g, const int b) {
                return sf::Color(static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g),
                                 static_cast<std::uint8_t>(b));
            };
            lua.new_usertype<Bristles>("Bristles", sol::constructors<sol::types<>>(), "stiffness", &Bristles::stiffness);
            engine::scripting::bind_part_ref<Bristles>(lua, "bristles");

            auto ecsType = lua.new_usertype<engine::ecs::ECS>("ECS", sol::no_constructor,
                "create_entity", &engine::ecs::ECS::createEntity);
            engine::scripting::lua_components_bind(lua, ecsType);
            lua["ecs"] = &ecs;
        }

        // runs the chunk; nullopt when it raised an error
        std::optional<sol::object> run(const std::string& code) {
            auto result = lua.safe_script(code, sol::script_pass_on_error);
            if (!result.valid()) return std::nullopt;
            return result.get<sol::object>();
        }

        double number(const std::string& code) {
            const auto result = run(code);
            return result && result->get_type() == sol::type::number ? result->as<double>() : -1.0;
        }

        bool truthy(const std::string& code) {
            const auto result = run(code);
            return result && result->get_type() == sol::type::boolean && result->as<bool>();
        }
    };
}

TEST(lua_add_keeps_a_component_the_entity_already_has) {
    LuaWorld world;
    const auto entity = world.ecs.createEntity();
    world.ecs.addComponent<Paint>(entity, Paint{.width = 5.f});
    world.lua["e"] = entity;
    CHECK(world.number("return ecs:add_paint(e).width") == 5.0);
    CHECK(world.ecs.getComponent<Paint>(entity).width == 5.f);
    // a new one starts from the defaults
    CHECK(world.number("local fresh = ecs:create_entity(); return ecs:add_paint(fresh).width") == 1.0);
}

TEST(lua_sees_a_marked_component_without_any_binding_code) {
    LuaWorld world;
    const auto entity = world.ecs.createEntity();
    world.ecs.addComponent<Nib>(entity);
    world.lua["e"] = entity;
    // its Lua name and type from the mark, its field as written in C++
    CHECK(world.number("return ecs:get_nib(e).inkLeft") == 3.0);
    CHECK(world.truthy("return ecs:has_nib(e) and components.Nib == NibComponent"));
    CHECK(world.run("ecs:get_nib(e).inkLeft = 1").has_value());
    CHECK(world.ecs.getComponent<Nib>(entity).inkLeft == 1.f);
    CHECK(world.number("return #ecs:entities_with_nib()") == 1.0);
    CHECK(world.run("ecs:remove_nib(e)").has_value());
    CHECK(!world.ecs.hasComponent<Nib>(entity));
    // a hidden field isn't there, and an unknown one can't be written
    CHECK(world.truthy("return ecs:add_paint(e).secret == nil"));
    CHECK(!world.run("ecs:get_paint(e).nonsense = 1").has_value());
    // a field takes only its own type
    CHECK(!world.run("ecs:get_paint(e).width = 'wide'").has_value());
}

TEST(lua_gets_colors_as_copies_but_can_still_set_them) {
    LuaWorld world;
    const auto entity = world.ecs.createEntity();
    world.ecs.addComponent<Paint>(entity);
    world.lua["e"] = entity;
    // kept across enough new components to move the pool: a copy, so still readable
    CHECK(world.number(R"(
        local color = ecs:get_paint(e).color
        for i = 1, 100 do ecs:add_paint(ecs:create_entity()) end
        color.r = 200
        return color.r)") == 200.0);
    CHECK(world.ecs.getComponent<Paint>(entity).color.r == 1);
    // a method's reference comes back as a copy too
    CHECK(world.number("local c = ecs:get_paint(e):color_ref(); c.g = 99; return c.g") == 99.0);
    CHECK(world.ecs.getComponent<Paint>(entity).color.g == 2);
    // assigning the whole field writes the component
    CHECK(world.run("ecs:get_paint(e).color = rgb(9, 8, 7)").has_value());
    CHECK(world.ecs.getComponent<Paint>(entity).color == sf::Color(9, 8, 7));
}

TEST(lua_values_of_a_component_are_lua_owned_copies) {
    LuaWorld world;
    // Type.new(): defaults; reflected methods, helper methods and properties work on it
    CHECK(world.number("local p = Paint.new(); p.width = 3; p:grow(1); return p:doubled() + p.area") == 8.0 + 16.0);
    // a helper handing back a component gives Lua its own copy
    CHECK(world.number("return Paint.wide(6).width") == 6.0);
    // a value isn't a reference: no entity to go stale
    CHECK(world.truthy("return Paint.new().is_valid == nil"));
}

TEST(lua_part_references_survive_pool_moves_and_go_stale_safely) {
    LuaWorld world;
    const auto entity = world.ecs.createEntity();
    world.ecs.addComponent<Brush>(entity, Brush{.head = Bristles{.stiffness = 2.f}});
    world.lua["e"] = entity;
    CHECK(world.number(R"(
        head = ecs:get_brush(e):head()
        for i = 1, 100 do ecs:add_brush(ecs:create_entity()) end
        head.stiffness = 7
        return head.stiffness)") == 7.0);
    CHECK(world.ecs.getComponent<Brush>(entity).head->stiffness == 7.f);
    // no head: nil, not a reference to nothing
    CHECK(world.truthy("return ecs:get_brush(ecs:add_brush(ecs:create_entity()).entity):head() == nil"));

    world.ecs.removeComponent<Brush>(entity);
    CHECK(!world.truthy("return head:is_valid()"));
    CHECK(!world.run("return head.stiffness").has_value());
}

TEST(lua_references_to_different_entities_read_their_own_component) {
    LuaWorld world;
    const auto first = world.ecs.createEntity();
    const auto second = world.ecs.createEntity();
    world.ecs.addComponent<Paint>(first, Paint{.width = 3.f});
    world.ecs.addComponent<Paint>(second, Paint{.width = 4.f});
    world.lua["a"] = first;
    world.lua["b"] = second;
    CHECK(world.number(R"(
        local ra, rb = ecs:get_paint(a), ecs:get_paint(b)
        local sum = 0
        for i = 1, 10 do sum = sum + ra.width * 10 + rb.width end
        rb.width = 6
        return sum + ra.width * 1000 + rb.width * 100)") == 340.0 + 3000.0 + 600.0);
    CHECK(world.ecs.getComponent<Paint>(first).width == 3.f);
    CHECK(world.ecs.getComponent<Paint>(second).width == 6.f);
}

TEST(lua_methods_through_a_reference_get_their_arguments_and_results) {
    LuaWorld world;
    const auto entity = world.ecs.createEntity();
    world.ecs.addComponent<Paint>(entity, Paint{.width = 2.f});
    world.lua["e"] = entity;
    CHECK(world.number(R"(
        local width, red = ecs:get_paint(e):widen(1, 4)
        return width * 10 + red)") == 121.0);
    CHECK(world.ecs.getComponent<Paint>(entity).width == 12.f);
    // reflected methods too
    CHECK(world.run("ecs:get_paint(e):grow(3)").has_value());
    CHECK(world.ecs.getComponent<Paint>(entity).width == 15.f);
    // for_each_ hands every one over, and may change what it walks
    CHECK(world.number(R"(
        local count = 0
        ecs:for_each_paint(function(entity, paint) count = count + 1; ecs:add_paint(ecs:create_entity()) end)
        return count)") == 1.0);
    // a method kept past its component's removal raises an error instead of running
    CHECK(world.run("late = ecs:get_paint(e); late_widen = late.widen").has_value());
    world.ecs.removeComponent<Paint>(entity);
    CHECK(!world.run("return late_widen(late, 1, 1)").has_value());
    CHECK(!world.run("return late:widen(1, 1)").has_value());
    CHECK(!world.run("return late.width").has_value());
    CHECK(!world.run("late.width = 5").has_value());
    CHECK(!world.truthy("return late:is_valid()"));
}

TEST(lua_uses_a_component_only_ms_use_component_names) {
    LuaWorld world;
    CHECK(engine::ecs::ComponentRegistry::instance().find(typeid(Stamp)) != nullptr);
    CHECK(world.number("local e = ecs:create_entity(); ecs:add_stamp(e); return ecs:get_stamp(e).mark") == 7.0);
    CHECK(world.truthy("return components.Stamp ~= nil"));
}

TEST(lua_names_an_unregistered_component_with_an_error_saying_so) {
    LuaWorld world;
    CHECK(engine::ecs::ComponentRegistry::instance().find(typeid(Smudge)) == nullptr);
    const auto errorOf = [&](const std::string& code) {
        auto result = world.lua.safe_script(code, sol::script_pass_on_error);
        return result.valid() ? std::string() : std::string(result.get<sol::error>().what());
    };
    const std::string accessor = errorOf("ecs:add_smudge(ecs:create_entity())");
    CHECK(accessor.find("no registered component has the Lua name 'smudge'") != std::string::npos);
    CHECK(accessor.find("MS_USE_COMPONENT") != std::string::npos);
    CHECK(errorOf("return components.Smudge").find("no registered component is called 'Smudge'") != std::string::npos);
    // other missing keys are still plain nil, and registered ones still work
    CHECK(world.truthy("return ecs.not_a_method == nil and ecs.add_paint ~= nil"));
}
