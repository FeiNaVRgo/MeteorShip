// The binding toolkit (engine/Scripting/LuaBind.h): structs as Lua types from their fields,
// hook contexts read-only, options tables read into structs, structs as tables.

#include "TestFramework.h"

#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "engine/Scripting/LuaBind.h"
#include "engine/Scripting/lua_sfml_bindings.h"

namespace scripting = ms::engine::scripting;
using ms::engine::ecs::Entity;
using ms::engine::ecs::NullEntity;

namespace {
    struct Thing {
        int id = 0;
    };

    enum class Fade { Quadratic, Linear, None };

    struct Context {
        Thing& thing;
        Entity entity = NullEntity;
        MS_LUA_MAYBE Entity source = NullEntity;
        MS_LUA_NAME("spread") float spreadDegrees = 0.f;
        MS_LUA_WRITABLE float cooldown = 0.f;
        MS_LUA_HIDDEN bool open = true;
        std::uint64_t seed = 0;
        sf::Vector2f position;
    };

    struct Settings {
        sf::Vector2f offset;
        int count = 0;
    };

    struct Options {
        float scale = 1.f;
        bool magnetic = false;
        std::string label;
        std::uint64_t seed = 0;
        std::optional<int> tier;
        sf::Color color = sf::Color::White;
        Fade fade = Fade::Quadratic;
    };

    struct Item {
        std::string id;
        int count = 0;
    };

    struct Summary {
        std::string pilotName;
        int wave = 0;
        std::optional<float> life;
        std::vector<Item> items;
        std::map<std::string, int> counters;
        sf::Vector2f at;
        MS_LUA_MAYBE Entity killer = NullEntity;
        MS_LUA_HIDDEN int secret = 0;
    };

    bool runs(sol::state& lua, const char* code) { return lua.safe_script(code, sol::script_pass_on_error).valid(); }

    // the error a script raised, or empty when it ran
    std::string errorOf(sol::state& lua, const char* code) {
        const sol::protected_function_result result = lua.safe_script(code, sol::script_pass_on_error);
        if (result.valid()) return {};
        const sol::error error = result;
        return error.what();
    }

    sol::optional<sol::table> table(sol::state& lua, const char* code) { return lua.safe_script(code).get<sol::table>(); }
}

TEST(lua_bind_view_reads_copies_and_follows_marks) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    scripting::lua_sfml_bind(lua);
    scripting::bind_struct<Thing>(lua, "Thing", {}, sol::no_constructor);
    scripting::bind_view<Context>(lua, "Context").property("doubled", [](const Context& c) { return c.spreadDegrees * 2.f; });

    Thing thing{.id = 7};
    Context context{.thing = thing, .entity = 3, .spreadDegrees = 1.5f, .seed = std::numeric_limits<std::uint64_t>::max(),
                    .position = {4.f, 5.f}};
    lua["context"] = &context;
    CHECK(runs(lua, "assert(context.thing.id == 7)"));       // a reference field: the thing itself
    CHECK(runs(lua, "assert(context.entity == 3)"));
    CHECK(runs(lua, "assert(context.source == nil)"));        // MS_LUA_MAYBE, NullEntity
    CHECK(runs(lua, "assert(context.spread == 1.5)"));        // MS_LUA_NAME
    CHECK(runs(lua, "assert(context.spread_degrees == nil)"));
    CHECK(runs(lua, "assert(context.open == nil)"));          // MS_LUA_HIDDEN
    CHECK(runs(lua, "assert(context.seed == -1)"));           // bit for bit
    CHECK(runs(lua, "assert(context.doubled == 3)"));
    CHECK(!runs(lua, "context.entity = 5"));                  // read-only
    CHECK(context.entity == 3);
    CHECK(runs(lua, "context.cooldown = 2"));                 // MS_LUA_WRITABLE
    CHECK(context.cooldown == 2.f);
    CHECK(runs(lua, "local p = context.position; p.x = 9"));  // a copy
    CHECK(context.position.x == 4.f);
    context.source = 11;
    CHECK(runs(lua, "assert(context.source == 11)"));
}

TEST(lua_bind_struct_fields_change_in_place) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    scripting::lua_sfml_bind(lua);
    scripting::bind_struct<Settings>(lua, "Settings", {}, sol::no_constructor);
    Settings settings;
    lua["settings"] = &settings;
    CHECK(runs(lua, "settings.count = 4; settings.offset.x = 6"));
    CHECK(settings.count == 4);
    CHECK(settings.offset.x == 6.f); // as sol binds members: in place
}

TEST(lua_read_options_fills_a_struct_and_names_mistakes) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    scripting::lua_sfml_bind(lua);

    const auto read = [&](const char* code) { return scripting::read_options<Options>(table(lua, code), "test"); };
    const auto options = read("return {scale = 2, label = 'x', seed = -1, tier = 3, color = {255, 0, 0}, fade = 'none'}");
    CHECK(options.scale == 2.f);
    CHECK(!options.magnetic); // left out: its default
    CHECK(options.label == "x");
    CHECK(options.seed == std::numeric_limits<std::uint64_t>::max());
    CHECK(options.tier == std::optional<int>(3));
    CHECK(options.color == sf::Color(255, 0, 0, 255));
    CHECK(options.fade == Fade::None);
    CHECK(read("return {color = sf.Color(1, 2, 3)}").color == sf::Color(1, 2, 3));
    CHECK(read("return {fade = 1}").fade == Fade::Linear);

    // no table: the defaults, or the values handed in
    CHECK(scripting::read_options<Options>(sol::nullopt, "test").scale == 1.f);
    CHECK(scripting::read_options<Options>(sol::nullopt, "test", Options{.scale = 3.f}).scale == 3.f);

    const auto failure = [&](const char* code) {
        try {
            (void)read(code);
        } catch (const std::exception& error) {
            return std::string(error.what());
        }
        return std::string();
    };
    CHECK(failure("return {scal = 2}").starts_with("test: no option 'scal' (takes scale, magnetic, label"));
    CHECK(failure("return {scale = 'big'}") == "test: 'scale' must be a number");
    CHECK(failure("return {magnetic = 1}") == "test: 'magnetic' must be true or false");
    CHECK(failure("return {fade = 'sudden'}") == "test: 'fade' must be one of quadratic, linear, none");
    CHECK(failure("return {1, 2}").starts_with("test: options are named"));
}

TEST(lua_to_table_gives_fields_lists_and_maps) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    scripting::lua_sfml_bind(lua);
    const Summary summary{.pilotName = "Rook",
                          .wave = 4,
                          .life = std::nullopt,
                          .items = {{"bolt", 2}, {"saw", 1}},
                          .counters = {{"kills", 12}},
                          .at = {1.f, 2.f},
                          .secret = 5};
    lua["summary"] = scripting::to_table(lua, summary);
    CHECK(runs(lua, "assert(summary.pilot_name == 'Rook' and summary.wave == 4)"));
    CHECK(runs(lua, "assert(summary.life == nil and summary.killer == nil and summary.secret == nil)"));
    CHECK(runs(lua, "assert(#summary.items == 2 and summary.items[2].id == 'saw' and summary.items[1].count == 2)"));
    CHECK(runs(lua, "assert(summary.counters.kills == 12)"));
    CHECK(runs(lua, "assert(summary.at.x == 1 and summary.at.y == 2)")); // an sf.Vector2f, as Lua knows it
    CHECK(errorOf(lua, "assert(summary.wave == 4)").empty());
}

TEST(lua_maybe_and_values_or_nil) {
    CHECK(!scripting::maybe(NullEntity));
    CHECK(scripting::maybe(4) == std::optional<Entity>(4));

    sol::state lua;
    lua.open_libraries(sol::lib::base);
    lua.set_function("pair", [](const bool some, sol::this_state state) {
        return scripting::values_or_nil(state, some ? std::optional(std::tuple(1, 2)) : std::nullopt);
    });
    CHECK(runs(lua, "local x, y = pair(true); assert(x == 1 and y == 2)"));
    CHECK(runs(lua, "local x, y = pair(false); assert(x == nil and y == nil and select('#', pair(false)) == 1)"));
}
