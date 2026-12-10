#ifndef METEORSHIP_SCREENREGISTRY_H
#define METEORSHIP_SCREENREGISTRY_H

// The Lua side of the XML screens (UI_SCREENS.md):
//
//   ui.screen("settings", {
//       open = function(screen) ... end,            -- each time the screen opens
//       data = function(screen) return { ... } end, -- what the XML's {bindings} read
//       update = function(screen, dt) ... end,      -- every frame (leave it out if not needed)
//       actions = { back = function(screen, event) ... end },
//   })
//
// scripts/lua/ui/*.lua all run when the game starts (DefinitionLoader::loadScreens) and
// F5 simply defines them again. The scene that shows a screen (SceneScreen) calls these
// functions. Kept apart so the tests can set it up.

#include <sol/sol.hpp>

namespace ms::scripting {
    // Makes the global `ui` table, unless a script state already has one.
    inline void installScreenRegistry(sol::state_view lua) {
        lua.script(R"lua(
            if ui then return end
            ui = { screens = {} }

            local HOOKS = { open = true, data = true, update = true }

            -- what a screen's functions get as `screen`: made new each time it opens, so
            -- whatever a script keeps in it lasts while the screen is open
            local Screen = {}
            Screen.__index = Screen
            -- data(screen) runs again before the next frame is drawn (it also does after
            -- every action)
            function Screen:refresh() rawset(self, "_refresh", true) end

            -- ui.screen(name, screen) -> screen. The layout is assets/screens/<name>.xml.
            function ui.screen(name, screen)
                if type(name) ~= "string" or not name:match("^[%w_]+$") then
                    error("ui.screen: the first argument must be the screen's name (letters, digits, _)", 2)
                end
                local function wrong(what) error("ui.screen('" .. name .. "'): " .. what, 3) end
                if type(screen) ~= "table" then wrong("the second argument must be a table") end
                for key, value in pairs(screen) do
                    if HOOKS[key] then
                        if type(value) ~= "function" then wrong("'" .. key .. "' must be a function") end
                    elseif key == "actions" then
                        if type(value) ~= "table" then wrong("'actions' must be a table of functions") end
                        for action, handler in pairs(value) do
                            if type(action) ~= "string" or type(handler) ~= "function" then
                                wrong("'actions' must name functions: actions = { back = function(screen, event) ... end }")
                            end
                        end
                    else
                        wrong("has no '" .. tostring(key) .. "' (open, data, update, actions)")
                    end
                end
                ui.screens[name] = screen
                return screen
            end

            function ui._state(name) return setmetatable({ name = name }, Screen) end
        )lua");
    }
}

#endif //METEORSHIP_SCREENREGISTRY_H
