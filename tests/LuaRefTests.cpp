// What Lua gets for components and their parts (src/engine/LuaBindings/lua_component_refs.h):
// add_ keeps what is there (ECS audit, ECS5), and nothing Lua keeps points into a pool
// (ECS6). Test components stand in for the game's.

#include <cstdint>
#include <optional>
#include <string>
#include <tuple>

#include <SFML/Graphics/Color.hpp>
#include <sol/sol.hpp>

#include "TestFramework.h"
#include "engine/LuaBindings/lua_component_refs.h"
#include "engine/ECS/ECS.h"

using namespace ms;

namespace {
    struct Paint {
        sf::Color color{1, 2, 3};
        float width = 1.f;
    };

    // a component with a part Lua may keep
    struct Brush {
        std::optional<Paint> head;
        int uses = 0;
    };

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
            lua.new_usertype<Paint>("Paint", sol::constructors<sol::types<>>(),
                "color", &Paint::color,
                "width", &Paint::width,
                // a method handing back a reference into the component
                "color_ref", [](Paint& paint) -> sf::Color& { return paint.color; },
                // a method with arguments and two results
                "widen", [](Paint& paint, const float by, const float times) {
                    paint.width = (paint.width + by) * times;
                    return std::make_tuple(paint.width, paint.color.r);
                });
            lua.new_usertype<Brush>("Brush", sol::constructors<sol::types<>>(), "uses", &Brush::uses);

            auto ecsType = lua.new_usertype<engine::ecs::ECS>("ECS", sol::no_constructor,
                "create_entity", &engine::ecs::ECS::createEntity);
            engine::scripting::bind_component_access<Paint>(lua, ecsType, "paint");
            engine::scripting::bind_part_ref<Paint>(lua, "paint");
            auto brushRef = engine::scripting::bind_component_access<Brush>(lua, ecsType, "brush");
            brushRef["head"] = [](const engine::scripting::ComponentRef<Brush>& ref)
                -> std::optional<engine::scripting::PartRef<Paint>> {
                if (!ref.get().head) return std::nullopt;
                return engine::scripting::partOf<Paint>(
                    ref, [](Brush& brush) { return brush.head ? &*brush.head : nullptr; }, "brush head");
            };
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

TEST(lua_part_references_survive_pool_moves_and_go_stale_safely) {
    LuaWorld world;
    const auto entity = world.ecs.createEntity();
    world.ecs.addComponent<Brush>(entity, Brush{.head = Paint{.width = 2.f}});
    world.lua["e"] = entity;
    CHECK(world.number(R"(
        head = ecs:get_brush(e):head()
        for i = 1, 100 do ecs:add_brush(ecs:create_entity()) end
        head.width = 7
        return head.width)") == 7.0);
    CHECK(world.ecs.getComponent<Brush>(entity).head->width == 7.f);
    // a part's own value fields are copies as well
    CHECK(world.number("local c = head.color; c.b = 50; return c.b") == 50.0);
    CHECK(world.ecs.getComponent<Brush>(entity).head->color.b == 3);
    // no head: nil, not a reference to nothing
    CHECK(world.run("return ecs:get_brush(ecs:add_brush(ecs:create_entity()).entity):head() == nil")
              ->as<bool>());

    world.ecs.removeComponent<Brush>(entity);
    CHECK(!world.run("return head:is_valid()")->as<bool>());
    CHECK(!world.run("return head.width").has_value());
}

TEST(lua_references_to_different_entities_read_their_own_component) {
    // every read of one component type goes through one shared target in the Lua state,
    // pointed again for each read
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
    // a method kept past its component's removal raises an error instead of running
    CHECK(world.run("late = ecs:get_paint(e); late_widen = late.widen").has_value());
    world.ecs.removeComponent<Paint>(entity);
    CHECK(!world.run("return late_widen(late, 1, 1)").has_value());
    CHECK(!world.run("return late:widen(1, 1)").has_value());
    CHECK(!world.run("return late.width").has_value());
    CHECK(!world.run("late.width = 5").has_value());
}
