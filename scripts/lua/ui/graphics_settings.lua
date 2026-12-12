-- Settings -> GRAPHICS (assets/screens/graphics_settings.xml): bloom, vignette, screen
-- effects, lighting, darkness and normal maps. Every change applies at once and is saved
-- to settings.json when the game closes.

-- Each column's settings, top to bottom: a switch for a true/false value, else a slider.
-- `key` is the value's name in settings.graphics.
local EFFECTS = {
    { key = "bloom", label = "BLOOM", toggle = true },
    { key = "bloom_intensity", label = "GLOW", max = 2 },
    { key = "vignette", label = "VIGNETTE", max = 0.6 },
    { key = "screen_effects", label = "SCREEN FX", toggle = true },
}
local LIGHTING = {
    { key = "lighting", label = "LIGHTS", toggle = true },
    { key = "ambient", label = "AMBIENT", min = 0.4, max = 1.2 },
    { key = "normal_maps", label = "NORMALS", toggle = true },
    { key = "normal_strength", label = "SURFACE", max = 2 },
}

-- one row of the view: its control and the setting's value now
local function rows(controls)
    local list = {}
    for i, control in ipairs(controls) do
        local value = settings.graphics[control.key]
        list[i] = {
            key = control.key,
            label = control.label,
            toggle = control.toggle == true,
            slider = control.toggle ~= true,
            on = control.toggle == true and value or false,
            value = control.toggle ~= true and value or 0,
            min = control.min or 0,
            max = control.max or 1,
            step = control.step or 0.05,
        }
    end
    return list
end

local function refresh(self)
    self.model.effects = rows(EFFECTS)
    self.model.lighting = rows(LIGHTING)
end

ui.controller("graphics_settings", {
    initialize = refresh,
    -- a switch or slider changed: event.item is its row, event.value its new value
    set = function(self, event)
        settings.graphics[event.item.key] = event.value
        settings:apply_graphics()
        refresh(self)
    end,
    defaults = function(self)
        settings:reset_graphics()
        refresh(self)
    end,
    back = function() game.scene_manager:change_scene("settings") end,
})
