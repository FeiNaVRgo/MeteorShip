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

ui.screen("settings", {
    data = function()
        local note = "Drawing on " .. settings.renderer
        if settings.restart_needed then note = note .. " (restart to switch)" end
        return {
            drawing_options = drawing_options(),
            drawing = settings.gpu,
            collision_options = collision_options(),
            collision = settings.collision + 1,
            volume = settings.volume,
            volume_percent = math.floor(settings.volume * 100 + 0.5),
            renderer_note = note,
        }
    end,
    actions = {
        drawing = function(_, event) settings.gpu = event.value end,
        -- a GPU that fails to start leaves the CPU in use, which the list then shows
        collision = function(_, event) settings.collision = event.value - 1 end,
        volume = function(_, event)
            settings.volume = event.value
            audio.play("pickup", 1, 0)
        end,
        graphics = function() game.scene_manager:change_scene("graphics_settings") end,
        back = function() game.scene_manager:change_scene("main_menu") end,
    },
})
