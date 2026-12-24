-- The minimap and the waypoints' markers in space (assets/screens/minimap.xml), over the HUD for
-- the whole run. The run scene writes the ship, the enemies, landmarks and waypoints into the
-- model every frame (UI_SCREENS.md, A run's views); ui/parts/map_parts.lua draws them.

local map_parts = require("ui.parts.map_parts")

ui.controller("minimap", {
    draw = function(self, g, width, height)
        local model = self.model
        if not model.ship or model.covered then return end
        model.view_w, model.view_h = width, height
        map_parts.draw_beacons(g, model, width, height)
        if settings.map.minimap then map_parts.draw_minimap(g, model, width, height) end
    end,
})
