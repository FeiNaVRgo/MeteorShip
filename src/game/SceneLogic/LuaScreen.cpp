#include "game/SceneLogic/LuaScreen.h"

#include <format>
#include <utility>

#include <lua.hpp>

#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/Log.h"
#include "game/UI/ScreenData.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic {
    namespace {
        std::string scriptOf(const std::string& name) { return "scripts/lua/ui/" + name + ".lua"; }
    }

    LuaScreen::LuaScreen(engine::scripting::ScriptManager& scripts, std::string name) : scripts(scripts), name(std::move(name)) {}

    sol::table LuaScreen::currentDefinition() const {
        const sol::optional<sol::table> found = scripts.state()["ui"]["screens"][name];
        return found ? *found : sol::table{};
    }

    bool LuaScreen::redefined() const {
        lua_State* lua = scripts.state().lua_state();
        const int top = lua_gettop(lua);
        lua_rawgeti(lua, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
        lua_pushliteral(lua, "ui");
        lua_rawget(lua, -2);
        if (lua_type(lua, -1) == LUA_TTABLE) {
            lua_pushliteral(lua, "screens");
            lua_rawget(lua, -2);
            if (lua_type(lua, -1) == LUA_TTABLE) {
                lua_pushlstring(lua, name.data(), name.size());
                lua_rawget(lua, -2);
            } else {
                lua_pushnil(lua);
            }
        } else {
            lua_pushnil(lua);
        }
        bool changed = false;
        if (definition.valid()) {
            definition.push(lua);
            changed = lua_rawequal(lua, -1, -2) == 0;
        } else {
            changed = !lua_isnil(lua, -1);
        }
        lua_settop(lua, top);
        return changed;
    }

    void LuaScreen::report(const std::string_view what, const sol::protected_function_result& result) const {
        const sol::error error = result;
        const auto message = std::format("UI screen '{}': {} failed: {}", name, what, error.what());
        if (engine::logging::once(message)) engine::logging::error("{}", message);
    }

    void LuaScreen::setData(sol::table table) {
        data = std::move(table);
        if (state.valid()) state.raw_set("data", data);
    }

    void LuaScreen::open() {
        auto& lua = scripts.state();
        pending.clear();
        definition = currentDefinition();
        updateHook = sol::protected_function{};
        if (definition.valid()) {
            if (const sol::optional<sol::protected_function> hook = definition["update"]) updateHook = *hook;
        }
        data = sol::table{};
        state = sol::table{};
        stale = true;
        checked = false;

        const sol::optional<sol::protected_function> makeState = lua["ui"]["_state"];
        if (makeState) {
            if (auto made = (*makeState)(name); made.valid() && made.get_type() == sol::type::table) {
                state = made.get<sol::table>();
            }
        }
        if (!state.valid()) state = lua.create_table_with("name", name);

        if (!definition.valid()) {
            const auto message = std::format("UI screen '{}': nothing defines it; {} needs ui.screen(\"{}\", {{ ... }})", name,
                                             scriptOf(name), name);
            if (engine::logging::once(message)) engine::logging::error("{}", message);
            return;
        }
        if (const sol::optional<sol::protected_function> hook = definition["open"]) {
            if (auto result = (*hook)(state); !result.valid()) report("open(screen)", result);
        }
    }

    void LuaScreen::close() {
        pending.clear();
        updateHook = sol::protected_function{};
        data = sol::table{};
        state = sol::table{};
    }

    sol::table LuaScreen::getData() {
        if (!data.valid()) setData(scripts.state().create_table());
        return data;
    }

    void LuaScreen::runActions(const std::function<bool()>& stillShown) {
        auto& lua = scripts.state();
        auto events = std::exchange(pending, {});
        for (auto& event : events) {
            sol::optional<sol::protected_function> handler;
            if (definition.valid()) handler = definition["actions"][event.action].get<sol::optional<sol::protected_function>>();
            if (!handler) {
                const auto message = std::format("UI screen '{}': a control sends \"{}\", but there is no actions.{} in {}", name,
                                                 event.action, event.action, scriptOf(name));
                if (engine::logging::once(message)) engine::logging::warn("{}", message);
                continue;
            }
            auto details = lua.create_table_with("action", event.action);
            if (event.value.valid()) details["value"] = event.value;
            if (event.row.valid()) details["row"] = event.row;
            if (event.arg.valid()) details["arg"] = event.arg;
            if (auto result = (*handler)(state, details); !result.valid()) report("actions." + event.action, result);
            stale = true;
            // it opened another scene: whatever else was pressed was pressed on this screen
            if (stillShown && !stillShown()) return;
        }
    }

    void LuaScreen::reopenIfRedefined() {
        // F5 ran the script again: the screen opens anew with what it defines now
        if (redefined()) open();
    }

    void LuaScreen::update(const float elapsedTime, const std::function<bool()>& stillShown) {
        reopenIfRedefined();
        runActions(stillShown);
        if ((stillShown && !stillShown()) || !definition.valid()) return;
        if (updateHook.valid()) {
            // screen.data is there for it, whether the game fills it or data(screen) made it
            (void)getData();
            if (auto result = updateHook(state, elapsedTime); !result.valid()) report("update(screen, dt)", result);
        }
        if (state.valid()) {
            // screen:refresh() was called: raw reads, this runs every frame
            lua_State* lua = state.lua_state();
            state.push(lua);
            lua_pushliteral(lua, "_refresh");
            lua_rawget(lua, -2);
            if (lua_toboolean(lua, -1)) {
                lua_pushliteral(lua, "_refresh");
                lua_pushnil(lua);
                lua_rawset(lua, -4);
                stale = true;
            }
            lua_pop(lua, 2);
        }
    }

    void LuaScreen::makeData() {
        stale = false;
        if (definition.valid()) {
            if (const sol::optional<sol::protected_function> maker = definition["data"]) {
                auto result = (*maker)(state);
                if (!result.valid()) {
                    report("data(screen)", result); // the last data that worked stays
                } else if (result.get_type() != sol::type::table) {
                    const auto message = std::format("UI screen '{}': data(screen) must return a table", name);
                    if (engine::logging::once(message)) engine::logging::error("{}", message);
                } else {
                    setData(result.get<sol::table>());
                }
            }
        }
        // no data function: the layout shows what the game put in, or only what it says itself
        (void)getData();
    }

    void LuaScreen::check(ui::Ui& ui) {
        const auto version = ui.screensVersion();
        if (checked && version == checkedLayout) return;
        const auto* layout = ui.findScreen(name);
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
            const auto message = std::format("UI screen '{}': {}", name, problem);
            if (engine::logging::once(message)) engine::logging::warn("{}", message);
        }
        lua_settop(lua, top);
    }

    void LuaScreen::draw(ui::Ui& ui) {
        if (stale) makeData();
        check(ui);
        ui.screen(name, data, pending);
    }
}
