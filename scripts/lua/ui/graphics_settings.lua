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

-- what one setting shows; nil for a column that has run out
local function side(control)
    if control == nil then return nil end
    local entry = {
        key = control.key,
        label = control.label,
        toggle = control.toggle == true,
        slider = control.toggle ~= true,
        min = control.min or 0,
        max = control.max or 1,
        step = control.step or 0.05,
    }
    if entry.toggle then
        entry.on = settings.graphics[control.key]
    else
        entry.value = settings.graphics[control.key]
    end
    return entry
end

ui.screen("graphics_settings", {
    data = function()
        local lines = {}
        for i = 1, math.max(#EFFECTS, #LIGHTING) do
            lines[i] = { left = side(EFFECTS[i]), right = side(LIGHTING[i]) }
        end
        return { lines = lines }
    end,
    actions = {
        -- a switch or slider changed: event.arg is its key, event.value its new value
        set = function(_, event)
            settings.graphics[event.arg] = event.value
            settings:apply_graphics()
        end,
        defaults = function() settings:reset_graphics() end,
        back = function() game.scene_manager:change_scene("settings") end,
    },
})
