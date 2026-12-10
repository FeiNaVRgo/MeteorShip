#ifndef METEORSHIP_SCENESCREEN_H
#define METEORSHIP_SCENESCREEN_H

// A scene that is one XML + Lua screen (UI_SCREENS.md): the layout is
// assets/screens/<name>.xml, the data and what its controls do are the script's
// ui.screen("<name>", ...) in scripts/lua/ui/<name>.lua. The scene's name is the screen's.
// It has no C++ of its own: a new menu is a layout and a script.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <sol/sol.hpp>

#include "game/SceneLogic/Scenes/SceneBase.h"
#include "game/UI/ScreenEvent.h"

namespace ms::scene_logic::scenes {
    class SceneScreen : public SceneBase {
        sol::table definition; // ui.screens[name] as it was when the screen opened
        sol::table state;      // the `screen` its functions get, new each time it opens
        sol::table data;       // what the layout's bindings read: data(screen)'s table
        bool stale = true;     // data(screen) to run again before the next draw
        // the layout version last checked against the script (bindings, actions)
        std::uint64_t checkedLayout = 0;
        bool checked = false;
        // pressed in drawUI, carried out in the next update (never while the UI draws)
        std::vector<ui::ScreenEvent> pending;

        [[nodiscard]] sol::table currentDefinition() const;
        // a fresh state, then the script's open(screen)
        void open();
        void runActions();
        void makeData();
        // logs (once each) what doesn't fit between the layout and the script
        void check(ui::Ui& ui);
        // logs a failure of the script once
        void report(std::string_view what, const sol::protected_function_result& result) const;

    public:
        SceneScreen(Game& game, std::string name);

        void init() override;
        void destroy() override;
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENESCREEN_H
