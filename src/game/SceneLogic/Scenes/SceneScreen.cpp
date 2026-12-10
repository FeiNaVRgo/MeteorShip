#include "game/SceneLogic/Scenes/SceneScreen.h"

#include <format>
#include <utility>

#include <lua.hpp>

#include "engine/Utility/Log.h"
#include "game/Game.h"
#include "game/UI/ScreenData.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
    namespace {
        // the same Lua table (or both missing)
        bool same(const sol::reference& a, const sol::reference& b) {
            if (!a.valid() || !b.valid()) return a.valid() == b.valid();
            lua_State* lua = a.lua_state();
            a.push(lua);
            b.push(lua);
            const bool equal = lua_rawequal(lua, -1, -2) != 0;
            lua_pop(lua, 2);
            return equal;
        }

        std::string scriptOf(const std::string& name) { return "scripts/lua/ui/" + name + ".lua"; }
    }

    SceneScreen::SceneScreen(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    sol::table SceneScreen::currentDefinition() const {
        const sol::optional<sol::table> found = game.getScripts().state()["ui"]["screens"][getName()];
        return found ? *found : sol::table{};
    }

    void SceneScreen::report(const std::string_view what, const sol::protected_function_result& result) const {
        const sol::error error = result;
        const auto message = std::format("UI screen '{}': {} failed: {}", getName(), what, error.what());
        if (engine::logging::once(message)) engine::logging::error("{}", message);
    }

    void SceneScreen::open() {
        auto& lua = game.getScripts().state();
        pending.clear();
        definition = currentDefinition();
        data = sol::table{};
        stale = true;
        checked = false;

        const sol::optional<sol::protected_function> makeState = lua["ui"]["_state"];
        if (makeState) {
            if (auto made = (*makeState)(getName()); made.valid() && made.get_type() == sol::type::table) {
                state = made.get<sol::table>();
            }
        }
        if (!state.valid()) state = lua.create_table_with("name", getName());

        if (!definition.valid()) {
            const auto message = std::format("UI screen '{}': nothing defines it; {} needs ui.screen(\"{}\", {{ ... }})", getName(),
                                              scriptOf(getName()), getName());
            if (engine::logging::once(message)) engine::logging::error("{}", message);
            return;
        }
        if (const sol::optional<sol::protected_function> hook = definition["open"]) {
            if (auto result = (*hook)(state); !result.valid()) report("open(screen)", result);
        }
    }

    void SceneScreen::init() { open(); }

    void SceneScreen::destroy() {
        pending.clear();
        data = sol::table{};
        state = sol::table{};
    }

    void SceneScreen::runActions() {
        auto& lua = game.getScripts().state();
        auto events = std::exchange(pending, {});
        for (auto& event : events) {
            sol::optional<sol::protected_function> handler;
            if (definition.valid()) handler = definition["actions"][event.action].get<sol::optional<sol::protected_function>>();
            if (!handler) {
                const auto message = std::format("UI screen '{}': a control sends \"{}\", but there is no actions.{} in {}",
                                                 getName(), event.action, event.action, scriptOf(getName()));
                if (engine::logging::once(message)) engine::logging::warn("{}", message);
                continue;
            }
            auto details = lua.create_table_with("action", event.action);
            if (event.value.valid()) details["value"] = event.value;
            if (event.row.valid()) details["row"] = event.row;
            if (event.arg.valid()) details["arg"] = event.arg;
            if (auto result = (*handler)(state, details); !result.valid()) report("actions." + event.action, result);
            stale = true;
            // it opened another scene: whatever else was pressed was pressed on this one
            if (game.getSceneManager().getCurrentScene() != this) return;
        }
    }

    void SceneScreen::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        // F5 ran the script again: the screen opens anew with what it defines now
        if (!same(currentDefinition(), definition)) open();
        runActions();
        if (game.getSceneManager().getCurrentScene() != this || !definition.valid()) return;
        if (const sol::optional<sol::protected_function> hook = definition["update"]) {
            if (auto result = (*hook)(state, elapsedTime); !result.valid()) report("update(screen, dt)", result);
        }
        if (state.valid() && state.raw_get_or("_refresh", false)) {
            state.raw_set("_refresh", sol::lua_nil);
            stale = true;
        }
    }

    void SceneScreen::makeData() {
        stale = false;
        if (definition.valid()) {
            if (const sol::optional<sol::protected_function> maker = definition["data"]) {
                auto result = (*maker)(state);
                if (!result.valid()) {
                    report("data(screen)", result); // the last data that worked stays
                } else if (result.get_type() != sol::type::table) {
                    const auto message = std::format("UI screen '{}': data(screen) must return a table", getName());
                    if (engine::logging::once(message)) engine::logging::error("{}", message);
                } else {
                    data = result.get<sol::table>();
                }
            }
        }
        // no data function: the layout shows only what it says itself
        if (!data.valid()) data = game.getScripts().state().create_table();
    }

    void SceneScreen::check(ui::Ui& ui) {
        const auto version = ui.screensVersion();
        if (checked && version == checkedLayout) return;
        const auto* layout = ui.findScreen(getName());
        checked = true;
        checkedLayout = ui.screensVersion();
        if (!layout || !data.valid()) return;

        lua_State* lua = data.lua_state();
        const int top = lua_gettop(lua);
        data.push(lua);
        const int dataSlot = lua_gettop(lua);
        int actionsSlot = 0;
        if (definition.valid()) {
            definition.push(lua);
            lua_pushliteral(lua, "actions");
            lua_rawget(lua, -2);
            if (lua_type(lua, -1) == LUA_TTABLE) actionsSlot = lua_gettop(lua);
        }
        for (const auto& problem : ui::screen::problems(*layout, lua, dataSlot, actionsSlot)) {
            const auto message = std::format("UI screen '{}': {}", getName(), problem);
            if (engine::logging::once(message)) engine::logging::warn("{}", message);
        }
        lua_settop(lua, top);
    }

    void SceneScreen::drawUI(ui::Ui& ui) {
        if (stale) makeData();
        check(ui);
        ui.screen(getName(), data, pending);
    }
}
