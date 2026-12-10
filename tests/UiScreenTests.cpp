// XML + Lua screens (UI_SCREENS.md): reading layouts, the {bindings} read from Lua data,
// panel heights, what problems() finds between a layout and its script, what ui.screen
// accepts, and the shipped screens with their scripts.

#include "TestFramework.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/DataPath.h"
#include "game/Scripting/ScreenRegistry.h"
#include "game/UI/Layout.h"
#include "game/UI/ScreenData.h"

using namespace ms;
namespace layout = ui::layout;

namespace {
    layout::Screen read(const std::string_view xml) {
        auto screen = layout::parse(xml, "test");
        if (!screen) std::printf("  parse error: %s\n", screen.error().c_str());
        CHECK(screen.has_value());
        return screen ? *screen : layout::Screen{};
    }

    // the file is refused, and the reason says `part`
    bool refused(const std::string_view xml, const std::string_view part) {
        const auto screen = layout::parse(xml, "test");
        if (screen) return false;
        if (screen.error().find(part) == std::string::npos) std::printf("  refused for: %s\n", screen.error().c_str());
        return screen.error().find(part) != std::string::npos;
    }

    layout::Template words(const std::string_view text) {
        const auto screen = read(std::string("<screen><panel w='10'><text>") + std::string(text) + "</text></panel></screen>");
        return screen.nodes.empty() || screen.nodes[0].children.empty() ? layout::Template{} : screen.nodes[0].children[0].text;
    }

    bool has(const std::vector<std::string>& problems, const std::string_view part) {
        return std::ranges::any_of(problems, [&](const std::string& problem) { return problem.find(part) != std::string::npos; });
    }

    std::string fileText(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
}

TEST(ui_layout_reads_elements_with_their_defaults) {
    const auto screen = read(R"(
        <screen name="test">
          <layer background="true">
            <text anchor="center" y="-104" align="center" font="title" color="cyan" halo="true">METEORSHIP</text>
          </layer>
          <panel anchor="center" pivot="top" y="-56" w="260" look="none">
            <title>SETTINGS</title>
            <row h="32" cols="130 * 56">
              <text font="label" color="#102030">DRAWING</text>
              <combo options="names" value="{picked}" action="drawing" popup-w="300"/>
              <skip count="2"/>
            </row>
            <button action="back" style="tab-active" enabled="!busy">BACK</button>
          </panel>
          <panel w="600" h="300"><rule/><spacer h="12"/></panel>
        </screen>)");
    CHECK(screen.warnings.empty());
    CHECK(screen.nodes.size() == 3);
    if (screen.nodes.size() != 3) return;

    const auto& layer = screen.nodes[0];
    CHECK(layer.kind == layout::Kind::Layer && layer.background);
    CHECK(layer.children.size() == 1 && layer.children[0].halo && layer.children[0].align == layout::Align::Center);
    CHECK(layer.children[0].anchor.x == 0.5f && layer.children[0].y == -104.f);

    const auto& panel = screen.nodes[1];
    CHECK(panel.look == layout::Look::None && panel.width == 260.f && !panel.height.has_value());
    CHECK(panel.anchor.x == 0.5f && panel.anchor.y == 0.5f && panel.pivot.x == 0.5f && panel.pivot.y == 0.f);
    CHECK(panel.children.size() == 3);
    if (panel.children.size() != 3) return;
    const auto& title = panel.children[0];
    CHECK(title.kind == layout::Kind::Text && title.element == "title");
    CHECK(title.font == layout::Font::NumberLarge && title.halo && layout::usualHeight(title) == 34.f);
    CHECK(title.text.literal() == "SETTINGS" && title.text.constant());
    const auto& row = panel.children[1];
    CHECK(row.columns == std::vector<float>({130.f, 0.f, 56.f}));
    CHECK(row.children.size() == 3 && row.children[2].count == 2);
    CHECK(row.children[0].color.r == 0x10 && row.children[0].color.g == 0x20 && row.children[0].color.b == 0x30 &&
          row.children[0].color.a == 255);
    CHECK(row.children[1].options->keys == std::vector<std::string>{"names"});
    CHECK(row.children[1].value->keys == std::vector<std::string>{"picked"}); // braces are optional
    CHECK(row.children[1].popupWidth == 300.f && row.children[1].itemHeight == 26.f);
    const auto& button = panel.children[2];
    CHECK(button.style == layout::ButtonStyle::TabActive && button.enabled->negated && layout::usualHeight(button) == 40.f);

    // without anchor a panel hangs from the top-left corner, and without pivot by its own
    CHECK(screen.nodes[2].anchor.x == 0.f && screen.nodes[2].anchor.y == 0.f);
    CHECK(screen.nodes[2].pivot.x == 0.f && screen.nodes[2].pivot.y == 0.f && screen.nodes[2].height == 300.f);
    CHECK(layout::actions(screen) == std::vector<std::string>({"drawing", "back"}));
}

TEST(ui_layout_refuses_what_it_cant_draw) {
    CHECK(refused("<screen><panel w='10'><buton action='x'/></panel></screen>", "line 1: <buton> can't go in a <panel>"));
    CHECK(refused("<screen><panel w='10'><button>GO</button></panel></screen>", "needs an action"));
    CHECK(refused("<screen><panel w='10'><slider action='a'/></panel></screen>", "needs a value"));
    CHECK(refused("<screen><panel w='10'><combo action='a' value='v'/></panel></screen>", "needs options"));
    CHECK(refused("<screen><panel><rule/></panel></screen>", "needs a width"));
    CHECK(refused("<screen><panel w='10'><list><rule/></list></panel></screen>", "needs bind"));
    CHECK(refused("<screen><panel w='10'><text color='teal'>A</text></panel></screen>", "not a colour"));
    CHECK(refused("<screen><panel w='10'><text font='comic'>A</text></panel></screen>", "not a font"));
    CHECK(refused("<screen><panel w='10' anchor='middle'/></screen>", "not a point"));
    CHECK(refused("<screen><panel w='10'><row cols='10 x'/></panel></screen>", "'x' is neither a width"));
    CHECK(refused("<screen><panel w='10'><text>{left.}</text></panel></screen>", "is not a binding"));
    CHECK(refused("<screen><panel w='10'><text>{open</text></panel></screen>", "without"));
    CHECK(refused("<screen><panel w='10'><row><row/></row></panel></screen>", "<row> can't go in a <row>"));
    CHECK(refused("<screen><panel w='10'><button action='a'><text>A</text></button></panel></screen>", "can't hold other elements"));
    CHECK(refused("<screen><text>A</text></screen>", "can't go in a <screen>"));
    CHECK(refused("<panel w='10'/>", "one <screen>"));
    CHECK(refused("<screen><panel w='10'></screen>", "not readable XML"));
}

TEST(ui_layout_warns_about_what_it_ignores) {
    const auto screen = read("<screen name='other'><panel w='10' colour='cyan'><rule>words</rule></panel></screen>");
    CHECK(screen.warnings.size() == 3);
    CHECK(has(screen.warnings, "has no attribute 'colour'"));
    CHECK(has(screen.warnings, "shows no text"));
    CHECK(has(screen.warnings, "the file's name counts"));
}

TEST(ui_layout_reads_bindings_in_texts) {
    const auto volume = words("VOLUME {volume}%");
    CHECK(volume.parts.size() == 2 && !volume.constant() && !volume.single());
    CHECK(volume.parts[0].literal == "VOLUME " && volume.parts[0].path->keys == std::vector<std::string>{"volume"});
    CHECK(volume.parts[1].literal == "%" && !volume.parts[1].path);

    const auto single = words("{left.label}");
    CHECK(single.single() && single.single()->keys == std::vector<std::string>({"left", "label"}));
    CHECK(single.single()->text() == "left.label");

    const auto braces = words("{{not a binding}}");
    CHECK(braces.constant() && braces.literal() == "{not a binding}");
}

TEST(ui_scope_reads_rows_first_then_the_data) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    lua.script(R"(
        data = { name = "Vex", count = 80, part = 0.25, whole = 80.0, off = false, empty = {},
                 names = { "CPU", 3 }, rows = { { name = "row" }, "not a row", { other = 1 } } }
    )");
    lua_State* state = lua.lua_state();
    const sol::table data = lua["data"];
    data.push();
    const int top = lua_gettop(state);
    ui::screen::Scope scope(state, top);

    CHECK(scope.text(words("{name}: {count}, {part}, {whole}, {off}, [{missing}]")) == "Vex: 80, 0.25, 80, false, []");
    CHECK(scope.text(words("{empty}")) == "[table]");
    CHECK(scope.text(words("{rows.1.name} {names.2}")) == "row 3");
    CHECK(scope.texts(layout::Path{{"names"}, false}) == std::vector<std::string>({"CPU", "3"}));
    CHECK(scope.texts(layout::Path{{"name"}, false}).empty());
    CHECK(scope.number(layout::Path{{"part"}, false}) == 0.25);
    CHECK(scope.number(layout::Path{{"name"}, false}, 7.0) == 7.0);
    CHECK(scope.number(layout::Number{2.f, layout::Path{{"count"}, false}}) == 80.f);
    CHECK(scope.number(layout::Number{2.f, layout::Path{{"missing"}, false}}) == 2.f);
    CHECK(!scope.truthy(layout::Path{{"off"}, false}) && scope.truthy(layout::Path{{"off"}, true}));
    CHECK(!scope.truthy(layout::Path{{"missing"}, false}) && scope.truthy(layout::Path{{"count"}, false}));
    CHECK(scope.row() == 0);

    // the rows that are tables, each looked in before the data
    std::vector<std::string> seen;
    ui::screen::forEachRow(scope, layout::Path{{"rows"}, false}, [&] {
        CHECK(scope.row() != 0);
        seen.push_back(scope.text(words("{name}")));
    });
    CHECK(seen == std::vector<std::string>({"row", "Vex"}));
    CHECK(scope.row() == 0);
    CHECK(lua_gettop(state) == top);
    lua_settop(state, top - 1);
}

TEST(ui_panel_height_counts_rows_lists_and_ifs) {
    // the GRAPHICS page's shape: its old C++ said 32 + 34 + 8 + 2 + 8 + 16 + 8 + lines * 40 + 2 + 8 + 40 + 8
    const auto screen = read(R"(
        <screen><panel w="680">
          <title>GRAPHICS</title>
          <rule/>
          <row h="16"><skip/></row>
          <list bind="lines"><row h="32"><skip/></row></list>
          <rule if="hidden"/>
          <rule/>
          <row h="40"><skip/></row>
        </panel></screen>)");
    if (screen.nodes.empty()) return;
    sol::state lua;
    lua.script("data = { lines = { {}, {}, {}, {} } }");
    lua_State* state = lua.lua_state();
    sol::table(lua["data"]).push();
    ui::screen::Scope scope(state, lua_gettop(state));
    CHECK(ui::screen::panelHeight(screen.nodes[0], scope, 16.f, 8.f) == 166.f + 4.f * 40.f);
    lua.script("data.hidden = true; data.lines = {}");
    CHECK(ui::screen::panelHeight(screen.nodes[0], scope, 16.f, 8.f) == 166.f + 10.f);
    lua_pop(state, 1);
}

TEST(ui_problems_names_what_the_script_and_layout_miss) {
    const auto screen = read(R"(
        <screen><panel w="10">
          <text>{title} {nowhere}</text>
          <text if="also_nowhere">fine</text>
          <list bind="rows"><button action="pick" arg="{id}">{label} {title} {gone}</button></list>
          <list bind="none"><text>{unchecked}</text></list>
          <button action="back">BACK</button>
        </panel></screen>)");
    sol::state lua;
    lua.script(R"(
        data = { title = "T", rows = { { id = 1, label = "a" } }, none = {} }
        actions = { back = function() end, unused = function() end }
    )");
    lua_State* state = lua.lua_state();
    const int top = lua_gettop(state);
    sol::table(lua["data"]).push();
    sol::table(lua["actions"]).push();
    const auto problems = ui::screen::problems(screen, state, top + 1, top + 2);
    CHECK(lua_gettop(state) == top + 2);
    CHECK(has(problems, "action \"pick\", but the script's actions has no pick"));
    CHECK(has(problems, "actions.unused is never sent"));
    CHECK(has(problems, "line 3: <text> shows {nowhere}, but 'nowhere' is not in the data"));
    CHECK(has(problems, "shows {gone}, but 'gone' is not in the first item of rows nor the data"));
    CHECK(!has(problems, "also_nowhere") && !has(problems, "unchecked") && !has(problems, "{title}") && !has(problems, "{id}"));
    CHECK(problems.size() == 4);

    // no actions table at all: every action is missing; no data: bindings aren't checked
    lua_pushnil(state);
    const auto bare = ui::screen::problems(screen, state, lua_gettop(state), 0);
    CHECK(bare.size() == 2 && has(bare, "no pick") && has(bare, "no back"));
    lua_settop(state, top);
}

TEST(ui_screen_accepts_only_what_it_can_use) {
    sol::state lua;
    lua.open_libraries(sol::lib::base, sol::lib::string, sol::lib::table);
    scripting::installScreenRegistry(lua);
    const auto defines = [&](const std::string& code) { return lua.safe_script(code, sol::script_pass_on_error).valid(); };
    CHECK(defines("ui.screen('menu', { data = function() return {} end, actions = { go = function() end } })"));
    CHECK(defines("ui.screen('empty', {})"));
    CHECK(!defines("ui.screen('bad name', {})"));
    CHECK(!defines("ui.screen(3, {})"));
    CHECK(!defines("ui.screen('x', 'not a table')"));
    CHECK(!defines("ui.screen('x', { data = {} })"));
    CHECK(!defines("ui.screen('x', { actions = function() end })"));
    CHECK(!defines("ui.screen('x', { actions = { 'not named' } })"));
    CHECK(!defines("ui.screen('x', { action = {} })"));
    CHECK(lua["ui"]["screens"]["menu"].valid() && !lua["ui"]["screens"]["x"].valid());

    // the state its functions get: its name, and refresh() asking for new data
    CHECK(defines("state = ui._state('menu'); state:refresh()"));
    CHECK(lua["state"]["name"].get<std::string>() == "menu");
    CHECK(lua["state"]["_refresh"].get<bool>());
    // installing again keeps what was defined
    scripting::installScreenRegistry(lua);
    CHECK(lua["ui"]["screens"]["menu"].valid());
}

TEST(ui_shipped_screens_read_cleanly_and_match_their_scripts) {
    engine::scripting::ScriptManager scripts;
    scripting::installScreenRegistry(scripts.state());
    const auto folder = engine::utility::dataPath("assets/screens");
    int screens = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() != ".xml") continue;
        ++screens;
        const auto name = entry.path().stem().string();
        const auto screen = layout::parse(fileText(entry.path()), name);
        if (!screen) std::printf("  %s: %s\n", name.c_str(), screen.error().c_str());
        CHECK(screen.has_value());
        if (!screen) continue;
        for (const auto& warning : screen->warnings) std::printf("  %s: %s\n", name.c_str(), warning.c_str());
        CHECK(screen->warnings.empty());

        // its script defines it, with a function for every action and no others
        bool loaded = true;
        try {
            (void)scripts.load("scripts/lua/ui/" + name + ".lua");
        } catch (const std::exception& error) {
            std::printf("  %s\n", error.what());
            loaded = false;
        }
        CHECK(loaded);
        const sol::optional<sol::table> definition = scripts.state()["ui"]["screens"][name];
        CHECK(definition.has_value());
        if (!definition) continue;
        lua_State* state = scripts.state().lua_state();
        const int top = lua_gettop(state);
        lua_pushnil(state); // no data: the bindings need the game running
        const sol::optional<sol::table> actions = (*definition)["actions"];
        if (actions) actions->push();
        const auto problems = ui::screen::problems(*screen, state, top + 1, actions ? top + 2 : 0);
        for (const auto& problem : problems) std::printf("  %s: %s\n", name.c_str(), problem.c_str());
        CHECK(problems.empty());
        lua_settop(state, top);
    }
    CHECK(screens >= 3);
}
