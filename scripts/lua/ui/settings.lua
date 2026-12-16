-- SETTINGS (assets/screens/settings.xml): a tab for each part of the settings, each a list
-- of rows. Every change shows at once; BACK (or Escape) writes settings.json.
--
-- A tab is a list of rows, top to bottom. A row is one of:
--   { heading = "EFFECTS" }
--   { toggle = "BLOOM", get = function() return true end, set = function(on) end }
--   { slider = "GLOW", min = 0, max = 2, step = 0.05, get = ..., set = ..., shown = function(v) return "100%" end }
--   { choice = "MODE", options = function() return { "A", "B" } end, get = function() return 1 end, set = function(i) end }
--   { key = "THRUST", action = "thrust" }                       -- a control (game/Ship/Controls.h)
--   { field = "RUN SEED", get = function() return "" end, set = function(text) return true end }
-- Any row may also have `tip` (its tooltip, a text or a function), `off` (a function: true
-- greys it out) and `shown` (what it is set to, at the row's right end).
--
-- To add a setting: its field in src/game/Saves/SettingsData.h (it is then saved, and
-- readable here as settings.<part>.<field>), what reads it in the game, and a row below.

local function percent(v) return string.format("%d%%", math.floor(v * 100 + 0.5)) end
local function signed_percent(v)
    local p = math.floor(v * 100 + (v < 0 and -0.5 or 0.5))
    return (p > 0 and "+" or "") .. p .. "%"
end

-- a row for a value in settings.graphics, shown as soon as it changes
local function graphics(kind, label, key, extra)
    local row = extra or {}
    row[kind] = label
    row.get = function() return settings.graphics[key] end
    row.set = function(v)
        settings.graphics[key] = v
        settings:apply_graphics()
    end
    if kind == "slider" and not row.shown then row.shown = percent end
    return row
end

------------------------------------------------------------------------------------------
-- GRAPHICS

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

local GRAPHICS = {
    { heading = "EFFECTS" },
    graphics("toggle", "BLOOM", "bloom", { tip = "Bright things glow" }),
    graphics("slider", "GLOW", "bloom_intensity", { max = 2, off = function() return not settings.graphics.bloom end }),
    graphics("slider", "VIGNETTE", "vignette", { max = 0.6, tip = "How much the screen's corners darken" }),
    graphics("toggle", "SCREEN EFFECTS", "screen_effects", { tip = "Shockwaves, flashes and other effects over the whole screen" }),
    { heading = "LIGHTING" },
    graphics("toggle", "LIGHTS", "lighting", { tip = "Shots, explosions and the ship light up what is near them" }),
    graphics("slider", "AMBIENT", "ambient", { min = 0.4, max = 1.2, tip = "How bright it is where no light reaches",
                                               off = function() return not settings.graphics.lighting end }),
    graphics("toggle", "NORMAL MAPS", "normal_maps", { tip = "Sprites shaded by where the light comes from" }),
    graphics("slider", "SURFACE", "normal_strength", { max = 2, tip = "How deep the shading looks",
                                                      off = function() return not settings.graphics.normal_maps end }),
    { heading = "COLOUR" },
    graphics("slider", "BRIGHTNESS", "brightness", { min = -0.2, max = 0.2, step = 0.01, shown = signed_percent }),
    graphics("slider", "SATURATION", "saturation", { max = 1.5 }),
    { heading = "HARDWARE" },
    { choice = "DRAWING GPU", options = drawing_options, tip = "Takes a restart",
      get = function() return settings.gpu end,
      set = function(i) settings.gpu = i end },
    -- a GPU that fails to start leaves the CPU in use, which the list then shows
    { choice = "COLLISION", options = collision_options, tip = "Where the game works out what hits what",
      get = function() return settings.collision + 1 end,
      set = function(i) settings.collision = i - 1 end },
}

local function graphics_note()
    local note = "Drawing on " .. settings.renderer
    if settings.restart_needed then return note .. " (restart to switch)", "warn" end
    return note
end

------------------------------------------------------------------------------------------
-- WINDOW

local MODES = { "WINDOWED", "FULLSCREEN", "BORDERLESS" }
local LIMITS = { 0, 30, 60, 75, 120, 144, 165, 240 }

local function size_text(w, h) return w .. " x " .. h end

-- the screen's sizes, asked for once a visit (initialize forgets them)
local screen_sizes

-- the sizes to pick from, the window's own among them
local function window_sizes()
    screen_sizes = screen_sizes or settings:window_sizes()
    local sizes = {}
    for i, size in ipairs(screen_sizes) do sizes[i] = size end
    local window = settings.window
    local found = false
    for _, size in ipairs(sizes) do
        if size.width == window.width and size.height == window.height then found = true end
    end
    if not found then table.insert(sizes, 1, { width = window.width, height = window.height }) end
    return sizes
end

local function windowed() return not settings.window.fullscreen end

local function apply_window()
    settings:apply_window()
end

local WINDOW = {
    { heading = "DISPLAY" },
    { choice = "MODE", options = function() return MODES end,
      tip = "Borderless covers the screen with a window, which switches away quicker",
      get = function()
          local window = settings.window
          if not window.fullscreen then return 1 end
          return window.borderless and 3 or 2
      end,
      set = function(i)
          settings.window.fullscreen = i ~= 1
          settings.window.borderless = i == 3
          apply_window()
      end },
    { choice = "WINDOW SIZE", off = function() return not windowed() end,
      tip = "Fullscreen always fills the screen",
      options = function()
          local list = {}
          for i, size in ipairs(window_sizes()) do list[i] = size_text(size.width, size.height) end
          return list
      end,
      get = function()
          for i, size in ipairs(window_sizes()) do
              if size.width == settings.window.width and size.height == settings.window.height then return i end
          end
          return 1
      end,
      set = function(i)
          local size = window_sizes()[i]
          if not size then return end
          settings.window.width, settings.window.height = size.width, size.height
          apply_window()
      end },
    { heading = "FRAMES" },
    { toggle = "VSYNC", tip = "Frames wait for the screen: no tearing, no more frames than the screen shows",
      get = function() return settings.window.vsync end,
      set = function(on)
          settings.window.vsync = on
          apply_window()
      end },
    { choice = "FRAME LIMIT", off = function() return settings.window.vsync end,
      tip = "The most frames a second (not while VSYNC is on)",
      options = function()
          local list = {}
          for i, limit in ipairs(LIMITS) do list[i] = limit == 0 and "NONE" or tostring(limit) end
          return list
      end,
      get = function()
          for i, limit in ipairs(LIMITS) do
              if limit == settings.window.frame_limit then return i end
          end
          return 1
      end,
      set = function(i)
          settings.window.frame_limit = LIMITS[i] or 0
          apply_window()
      end },
    { toggle = "SHOW FPS", tip = "The frame rate in the corner",
      get = function() return settings.display.show_fps end,
      set = function(on)
          settings.display.show_fps = on
          settings:apply_display()
      end },
}

------------------------------------------------------------------------------------------
-- AUDIO

local AUDIO = {
    { heading = "SOUND" },
    { slider = "VOLUME", max = 1, shown = percent,
      get = function() return settings.volume end,
      set = function(v)
          settings.volume = v
          audio.play("pickup", 1, 0)
      end },
    { toggle = "MUTE IN BACKGROUND", tip = "No sound while the game's window isn't in front",
      get = function() return settings.audio.mute_unfocused end,
      set = function(on)
          settings.audio.mute_unfocused = on
          settings:apply_audio()
      end },
}

------------------------------------------------------------------------------------------
-- KEYBINDS

local KEYBINDS = {
    { heading = "FLYING" },
    { key = "THRUST", action = "thrust" },
    { key = "REVERSE", action = "reverse" },
    { key = "TURN LEFT", action = "turn_left" },
    { key = "TURN RIGHT", action = "turn_right" },
    { heading = "FIGHTING" },
    { key = "FIRE", action = "fire" },
    { key = "ABILITY 1", action = "ability_1", tip = "The pilot's first ability" },
    { key = "ABILITY 2", action = "ability_2", tip = "The pilot's second ability" },
    { key = "ABILITY 3", action = "ability_3", tip = "The pilot's third ability" },
    { key = "ABILITY 4", action = "ability_4", tip = "The pilot's fourth ability" },
    { heading = "THE RUN" },
    { key = "PICK UP", action = "interact", tip = "Picks up the item in reach" },
    { key = "LOADOUT", action = "loadout", tip = "Opens every slot, to move items around" },
}

-- keys that are always the game's own: Escape (pause, back), F1-F3 (debug), F5 (reload), F12 (console)
local FIXED = { Escape = true, F1 = true, F2 = true, F3 = true, F5 = true, F12 = true }

-- an action's name on its row, for "swapped with ..."
local function action_label(action)
    for _, row in ipairs(KEYBINDS) do
        if row.action == action then return row.key end
    end
    return action
end

------------------------------------------------------------------------------------------
-- GAMEPLAY

local GAMEPLAY = {
    { heading = "RUNS" },
    { field = "RUN SEED", tip = "Empty or 0: a new seed every run. Any other number plays the same run again (game.log names each run's seed). Enter sets it.",
      get = function()
          local seed = settings.gameplay.seed
          return seed == 0 and "" or tostring(seed)
      end,
      shown = function() return settings.gameplay.seed == 0 and "RANDOM" or "FIXED" end,
      set = function(text)
          text = text:gsub("%s", "")
          if text == "" then text = "0" end
          if not text:match("^%d+$") or #text > 18 then return false, "A seed is a whole number, at most 18 digits" end
          settings.gameplay.seed = math.tointeger(tonumber(text)) or 0
          return true
      end },
    { toggle = "PAUSE IN BACKGROUND", tip = "A run pauses when the game's window goes to the background",
      get = function() return settings.gameplay.pause_unfocused end,
      set = function(on) settings.gameplay.pause_unfocused = on end },
    { heading = "ON SCREEN" },
    { toggle = "HEALTH BARS", tip = "Bars over damaged enemies",
      get = function() return settings.gameplay.health_bars end,
      set = function(on) settings.gameplay.health_bars = on end },
    { toggle = "OFFSCREEN MARKERS", tip = "Arrows at the screen's edge pointing at enemies out of sight",
      get = function() return settings.gameplay.offscreen_markers end,
      set = function(on) settings.gameplay.offscreen_markers = on end },
}

------------------------------------------------------------------------------------------
-- the tabs

local TABS = {
    { name = "GRAPHICS", rows = GRAPHICS, note = graphics_note, reset = { "graphics" } },
    { name = "WINDOW", rows = WINDOW, note = function() return "Fullscreen uses the desktop's resolution" end,
      reset = { "window", "display" } },
    { name = "AUDIO", rows = AUDIO, reset = { "audio" } },
    { name = "KEYBINDS", rows = KEYBINDS, reset = { "controls" },
      note = function() return "Click a control, then press a key or mouse button (Escape cancels). Escape, F1-F3, F5 and F12 stay the game's own." end },
    { name = "GAMEPLAY", rows = GAMEPLAY, reset = { "gameplay" } },
}
-- the tab shown last, kept for the next visit
local last_tab = 1

local KINDS = { "heading", "toggle", "slider", "choice", "key", "field" }

local function value_of(x) if type(x) == "function" then return x() end return x end

-- the view's row for a row of the tab, with every kind's switch set (false, not nil, so
-- the bindings don't look in the model)
local function view_row(self, index, row)
    local item = { index = index, control = row.heading == nil, off = row.off ~= nil and row.off() or false,
                   tip = value_of(row.tip) }
    for _, kind in ipairs(KINDS) do
        item[kind] = row[kind] ~= nil
        if row[kind] then item.label = row[kind] end
    end
    if row.toggle then
        item.on = row.get() == true
    elseif row.slider then
        local value = row.get()
        item.value, item.min, item.max, item.step = value, row.min or 0, row.max or 1, row.step or 0.05
        if row.shown then item.shown = row.shown(value) end
    elseif row.choice then
        item.options = row.options()
        item.picked = row.get()
    elseif row.key then
        local listening = self.listening == row.action
        local input = controls.input(row.action)
        item.key_text = listening and "PRESS A KEY OR BUTTON..." or (input and controls.label(input) or "-")
        item.key_style = listening and "" or "secondary"
        item.action = row.action
    elseif row.field then
        item.text = row.get()
    end
    if row.shown and not row.slider then item.shown = row.shown() end
    return item
end

local function refresh(self)
    local model = self.model
    local tabs = {}
    for i, tab in ipairs(TABS) do
        tabs[i] = { index = i, label = tab.name, style = i == self.tab_index and "tab-active" or "tab" }
    end
    model.tabs = tabs

    local tab = TABS[self.tab_index]
    local rows = {}
    for i, row in ipairs(tab.rows) do rows[i] = view_row(self, i, row) end
    model.rows = rows

    -- a message from the last change, else what the tab says
    local note, color = self.message, self.message_color
    if not note and tab.note then note, color = tab.note() end
    model.note = note or ""
    model.note_color = color or "text-dim"
    model.defaults_text = "DEFAULTS: " .. tab.name
end

local function say(self, message, color)
    self.message, self.message_color = message, color
end

local function back()
    settings:save()
    game.scene_manager:change_scene("main_menu")
end

ui.controller("settings", {
    initialize = function(self)
        screen_sizes = nil
        self.tab_index = last_tab
        self.frame = 0
        refresh(self)
    end,

    update = function(self, dt) self.frame = self.frame + 1 end,

    tab = function(self, event)
        self.tab_index = event.item.index
        last_tab = self.tab_index
        self.listening = nil
        say(self, nil)
        refresh(self)
    end,

    -- a switch, slider, list or text field changed: event.item is its row, event.value its value
    set = function(self, event)
        local row = TABS[self.tab_index].rows[event.item.index]
        if not row or not row.set then return end
        say(self, nil)
        local ok, message = row.set(event.value)
        if ok == false then say(self, message, "warn") end
        refresh(self)
    end,

    -- a control's button: the next key or mouse button pressed is its new one
    listen = function(self, event)
        self.listening = event.item.action
        self.listen_frame = self.frame
        say(self, nil)
        refresh(self)
    end,

    key = function(self, name)
        if self.listening then
            -- the click that started listening comes in the same frame: not the new button
            if self.frame == self.listen_frame then return true end
            if name == "Escape" then
                self.listening = nil
                say(self, nil)
            elseif FIXED[name] then
                say(self, name .. " is the game's own; press another key", "warn")
            elseif controls.is_input(name) then
                local action = self.listening
                local ok, swapped = controls.bind(action, name)
                self.listening = nil
                if ok and swapped then
                    -- "TURN LEFT: UP (THRUST moved to A)"
                    say(self, action_label(action) .. ": " .. controls.label(name) .. " (" .. action_label(swapped) ..
                        " moved to " .. controls.label(controls.input(swapped)) .. ")")
                else
                    say(self, nil)
                end
            end
            refresh(self)
            return true
        end
        if name == "Escape" then
            back()
            return true
        end
    end,

    defaults = function(self)
        local tab = TABS[self.tab_index]
        for _, part in ipairs(tab.reset) do
            if part == "controls" then controls.reset() else settings:reset(part) end
        end
        self.listening = nil
        say(self, tab.name .. " is back to its defaults")
        refresh(self)
    end,

    back = back,
})
