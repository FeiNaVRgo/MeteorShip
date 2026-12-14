#ifndef METEORSHIP_UIREGISTRY_H
#define METEORSHIP_UIREGISTRY_H

// The Lua side of the UI's views (UI_SCREENS.md, Controllers):
//
//   ui.controller("settings", {
//       initialize = function(self) ... end, -- when the view is made; self.<fx:id> are its nodes
//       update = function(self, dt) ... end,  -- every frame it is shown (leave it out if not needed)
//       volume = function(self, event) ... end, -- onAction="#volume" and the like
//   })
//
// A game runs its controller scripts when it starts (MeteorShip: scripts/lua/ui/*.lua, in
// DefinitionLoader::loadScreens) and may run them again (F5); a view whose controller is
// defined again is made anew. The stage (ui/Graph/Stage.cpp) makes each view's `self`: the
// controller's functions, its fx:id nodes, self.model (what ${bindings} read), self.view (its
// outermost node) and self.name. Kept apart so the tests can set it up.

#include <sol/sol.hpp>

namespace ms::ui::lua {
    // Makes ui.controllers and ui.controller, unless a script state already has them.
    inline void installUiRegistry(sol::state_view lua) {
        lua.script(R"lua(
            ui = ui or {}
            if ui.controllers then return end
            ui.controllers = {}

            local OWN = { model = true, view = true, name = true }

            -- ui.controller(name, controller) -> controller. The view is assets/screens/<name>.xml
            -- (or any view whose fx:controller names it).
            function ui.controller(name, controller)
                if type(name) ~= "string" or not name:match("^[%w_]+$") then
                    error("ui.controller: the first argument must be the controller's name (letters, digits, _)", 2)
                end
                local function wrong(what) error("ui.controller('" .. name .. "'): " .. what, 3) end
                if type(controller) ~= "table" then wrong("the second argument must be a table") end
                for key, value in pairs(controller) do
                    if type(key) ~= "string" then wrong("its keys must be names") end
                    if OWN[key] then wrong("'" .. key .. "' is the stage's (self." .. key .. "); call yours something else") end
                    if (key == "initialize" or key == "update") and type(value) ~= "function" then
                        wrong("'" .. key .. "' must be a function")
                    end
                end
                ui.controllers[name] = controller
                return controller
            end
        )lua");
    }
}

#endif //METEORSHIP_UIREGISTRY_H
