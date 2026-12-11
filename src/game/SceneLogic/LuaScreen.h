#ifndef METEORSHIP_LUASCREEN_H
#define METEORSHIP_LUASCREEN_H

// One XML + Lua screen while it is shown (UI_SCREENS.md): its script's ui.screen("<name>",
// ...) functions called at the right times, its data, and what its controls sent. A scene
// owns one: SceneScreen is nothing else, the main scene's HUD is one next to its world.
//
// A frame: update(dt) runs last frame's actions and the script's update, then draw(ui)
// makes the data if it is stale and draws the layout. Actions never run while the UI draws.

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <sol/sol.hpp>

#include "game/UI/ScreenEvent.h"

namespace ms::engine::scripting {
    class ScriptManager;
}

namespace ms::ui {
    class Ui;
}

namespace ms::scene_logic {
    class LuaScreen {
        engine::scripting::ScriptManager& scripts;
        std::string name;
        sol::table definition; // ui.screens[name] as it was when the screen opened
        sol::protected_function updateHook; // definition.update, looked up when it opened
        sol::table state;      // the `screen` its functions get, new each time it opens
        sol::table data;       // what the layout's bindings read
        bool stale = true;     // data(screen) to run again before the next draw
        // the layout version last checked against the script (bindings, actions)
        std::uint64_t checkedLayout = 0;
        bool checked = false;
        // pressed while drawing, carried out in the next update
        std::vector<ui::ScreenEvent> pending;

        [[nodiscard]] sol::table currentDefinition() const;
        // ui.screens[name] is no longer the table it opened with (F5); raw reads, every frame
        [[nodiscard]] bool redefined() const;
        void runActions(const std::function<bool()>& stillShown);
        void makeData();
        void setData(sol::table table);
        void check(ui::Ui& ui);
        void report(std::string_view what, const sol::protected_function_result& result) const;

    public:
        LuaScreen(engine::scripting::ScriptManager& scripts, std::string name);

        [[nodiscard]] const std::string& getName() const { return name; }
        // a fresh `screen`, then the script's open(screen)
        void open();
        void close();
        // The table the layout reads (also screen.data in Lua). A screen with a data
        // function gets its result; one without gets an empty table that lasts while it is
        // open, which the game may fill (the HUD's readings).
        sol::table getData();
        // Last frame's actions, then update(screen, dt), then screen:refresh(). Opens the
        // screen anew when F5 defined it again. `stillShown` says whether an action has
        // left the screen (another scene opened): the rest of the presses are dropped then.
        void update(float elapsedTime, const std::function<bool()>& stillShown = {});
        // F5 defined the screen again: it opens anew (update does this too; a game that
        // fills the data calls it first, so the fresh data gets this frame's readings)
        void reopenIfRedefined();
        void draw(ui::Ui& ui);
    };
}

#endif //METEORSHIP_LUASCREEN_H
