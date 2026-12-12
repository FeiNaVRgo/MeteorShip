-- SETTINGS (assets/screens/settings.xml): which GPU draws (from the next start), which one
-- runs collision, the volume, and the way to the GRAPHICS page. Every change applies at
-- once and is saved to settings.json when the game closes.

-- the GPUs that can draw, fastest first
local function drawing_options()
    local names = settings:gpus()
    -- nothing to choose from (not Linux, or the kernel lists none): the one drawing now
    if #names == 0 then names = { settings.renderer } end
    return names
end

-- the CPU first, then every GPU collision can run on
local function collision_options()
    local gpus = settings:collision_gpus()
    local cpu = "CPU"
    if not settings.opencl then
        cpu = "CPU (built without OpenCL)"
    elseif #gpus == 0 then
        cpu = "CPU (no GPU found)"
    end
    local options = { cpu }
    for _, name in ipairs(gpus) do options[#options + 1] = name end
    return options
end

-- what the view's ${bindings} show, from the settings as they are now
local function refresh(self)
    local model = self.model
    model.drawing_options = drawing_options()
    model.drawing = settings.gpu
    model.collision_options = collision_options()
    model.collision = settings.collision + 1
    model.volume = settings.volume
    model.volume_percent = math.floor(settings.volume * 100 + 0.5)
    model.renderer_note = "Drawing on " .. settings.renderer
    if settings.restart_needed then model.renderer_note = model.renderer_note .. " (restart to switch)" end
end

ui.controller("settings", {
    initialize = refresh,
    drawing = function(self, event)
        settings.gpu = event.value
        refresh(self)
    end,
    -- a GPU that fails to start leaves the CPU in use, which the list then shows
    collision = function(self, event)
        settings.collision = event.value - 1
        refresh(self)
    end,
    volume = function(self, event)
        settings.volume = event.value
        audio.play("pickup", 1, 0)
        refresh(self)
    end,
    graphics = function() game.scene_manager:change_scene("graphics_settings") end,
    back = function() game.scene_manager:change_scene("main_menu") end,
})
