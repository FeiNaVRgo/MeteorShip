-- Stand-ins for what the game gives the views' controllers (UI_SCREENS.md lists the real
-- ones), so the UI editor can show any view without a running game. Run before the
-- controllers, and again (fresh) before each view is shown; a view's own sample,
-- samples/<view>.lua, may change any of them for its view.
--
-- What a view asks the game to do is noted (editor.note) and listed in the editor's Log tab.

local function note(text) editor.note(text) end

local function call(name, ...)
    local words = {}
    for i = 1, select("#", ...) do
        local value = select(i, ...)
        words[#words + 1] = type(value) == "string" and string.format("%q", value) or tostring(value)
    end
    note(name .. "(" .. table.concat(words, ", ") .. ")")
end

------------------------------------------------------------------------------------------
-- game: scenes, the next run, closing

game = {
    scene_manager = {
        change_scene = function(_, name) note("change scene to " .. name) end,
    },
    run_setup = { pilot = "rook", profile = 1, slot = 1, resume = false },
    request_close = function() note("close the game") end,
}

effects = { trigger = function(name) call("effects.trigger", name) end }
audio = { play = function(name) call("audio.play", name) end }

------------------------------------------------------------------------------------------
-- settings

settings = {
    volume = 0.8,
    gpu = 1,
    renderer = "NVIDIA GeForce RTX 3060 Laptop GPU",
    restart_needed = false,
    opencl = true,
    collision = 1,
    graphics = {
        bloom = true, bloom_intensity = 1.0, vignette = 0.35, screen_effects = true,
        lighting = true, ambient = 1.0, normal_maps = true, normal_strength = 1.0,
        brightness = 0.0, saturation = 1.0, gpu = "fastest",
    },
    window = { width = 1280, height = 720, fullscreen = false, borderless = false, vsync = false, frame_limit = 0 },
    audio = { master_volume = 0.8, mute_unfocused = false },
    gameplay = { seed = 0, pause_unfocused = false, health_bars = true, offscreen_markers = true },
    map = { minimap = true, corner = "bottom_right", offset_x = 16, offset_y = 24, size = 220, shape = "square", zoom = 4,
            turn = false, opacity = 0.8, compass = true, readout = true, theme = "holo", mark_size = 1.0, grid = true,
            regions = true, enemies = true, rocks = true, loot = true, pull = true, landmarks = true, names = true,
            waypoints = true, beacons = true, distances = true, pause = true },
    display = { show_fps = true },
    gpus = function() return { "NVIDIA GeForce RTX 3060 Laptop GPU", "Intel UHD Graphics" } end,
    collision_gpus = function() return { "NVIDIA GeForce RTX 3060 Laptop GPU" } end,
    window_sizes = function()
        return { { width = 1920, height = 1080 }, { width = 1600, height = 900 }, { width = 1280, height = 720 } }
    end,
    apply_graphics = function() note("settings:apply_graphics()") end,
    apply_window = function() note("settings:apply_window()") end,
    apply_audio = function() note("settings:apply_audio()") end,
    apply_display = function() note("settings:apply_display()") end,
    reset = function(_, part) call("settings:reset", part) return true end,
    reset_graphics = function() note("settings:reset_graphics()") end,
    save = function() note("settings:save()") return true end,
}

-- the player's controls (game/Ship/Controls.h), on their defaults
local control_list = { "thrust", "reverse", "turn_left", "turn_right", "fire", "interact", "loadout",
                       "map", "minimap", "map_zoom_in", "map_zoom_out", "waypoint", "ability_1", "ability_2", "ability_3", "ability_4" }
local DEFAULT_INPUTS = { thrust = "W", reverse = "S", turn_left = "A", turn_right = "D", fire = "MouseLeft",
                         interact = "E", loadout = "Tab", map = "M", minimap = "N", map_zoom_in = "Equal",
                         map_zoom_out = "Hyphen", waypoint = "B", ability_1 = "LShift", ability_2 = "Space",
                         ability_3 = "Q", ability_4 = "R" }
local inputs = {}
for action, input in pairs(DEFAULT_INPUTS) do inputs[action] = input end
local SHORT = { Equal = "=", Hyphen = "-", LShift = "SHIFT", RShift = "SHIFT", LControl = "CTRL", LAlt = "ALT", Escape = "ESC",
                MouseLeft = "MOUSE L", MouseRight = "MOUSE R", MouseMiddle = "MOUSE M" }

controls = {
    list = function() return control_list end,
    input = function(action) return inputs[action] end,
    label = function(name) return SHORT[name] or string.upper(name) end,
    is_input = function(name) return name ~= "Unknown" end,
    bind = function(action, name)
        call("controls.bind", action, name)
        local swapped
        for other, input in pairs(inputs) do
            if other ~= action and input == name then
                inputs[other] = inputs[action]
                swapped = other
            end
        end
        inputs[action] = name
        return true, swapped
    end,
    reset = function()
        note("controls.reset()")
        for action, input in pairs(DEFAULT_INPUTS) do inputs[action] = input end
    end,
    is_down = function() return false end,
}

------------------------------------------------------------------------------------------
-- save files and their runs

local files = {
    { name = "IRONSIDE", created = "2026-11-02", best_score = 48210, best_wave = 14, runs_started = 37, runs_lost = 34,
      play_time = 41 * 3600 + 12 * 60, runs = 2 },
    { name = "SECOND SHIFT", created = "2026-12-01", best_score = 9120, best_wave = 6, runs_started = 5, runs_lost = 5,
      play_time = 2 * 3600 + 40 * 60, runs = 0 },
    false,
}
local runs = {
    [1] = {
        { pilot = "vex", pilot_name = "Vex", saved_at = "2026-12-12 23:41", wave = 9, score = 21480, time = 14 * 60 + 5 },
        false,
        { pilot = "rook", pilot_name = "Rook", saved_at = "2026-12-10 19:02", wave = 3, score = 2210, time = 4 * 60 + 51 },
    },
}
local selected = 1

saves = {
    count = 3,
    slots = 3,
    reload = function() note("saves.reload()") end,
    file = function(i) return files[i] or nil end,
    create = function(i)
        call("saves.create", i)
        files[i] = { name = "FILE " .. i, created = "2026-12-13", best_score = 0, best_wave = 0, runs_started = 0, runs_lost = 0,
                     play_time = 0, runs = 0 }
    end,
    erase = function(i)
        call("saves.erase", i)
        files[i] = false
    end,
    select = function(i)
        call("saves.select", i)
        selected = i
    end,
    selected = function() return selected end,
    rename = function(i, name)
        call("saves.rename", i, name)
        if files[i] then files[i].name = name end
    end,
    run = function(i, slot) return runs[i] and runs[i][slot] or nil end,
    abandon = function(i, slot)
        call("saves.abandon", i, slot)
        if runs[i] then runs[i][slot] = false end
    end,
}

------------------------------------------------------------------------------------------
-- pilots

local function pilot_card(id, name, portrait, file_number, locked)
    local cards = {
        rook = {
            description = "Steady hands, standard kit. Overdrive doubles the fire rate for a few seconds.",
            ship = "JetFighter-Var1-Spritesheet", ship_name = "Standard hull",
            stats = { { name = "HULL", percent = 0 }, { name = "SPEED", percent = 0 }, { name = "HANDLING", percent = 0 },
                      { name = "FIRE RATE", percent = 0 } },
            abilities = { { name = "Overdrive", detail = "fire rate x2 for 4 s, every 12 s", key = "LSHIFT" } },
            kit = "Repeater, Spark",
        },
        vex = {
            description = "Fast, fragile, and never where you aimed. Kills bring the next Blink closer.",
            ship = "JetFighter-Var2-Spritesheet", ship_name = "Interceptor",
            stats = { { name = "HULL", percent = -25 }, { name = "SPEED", percent = 20 }, { name = "HANDLING", percent = 25 },
                      { name = "FIRE RATE", percent = 10 } },
            abilities = { { name = "Blink", detail = "jump ahead, unhurt for a moment", key = "LSHIFT" } },
            kit = "Repeater, Keen Edge, Ricochet Shard",
        },
        bastion = {
            description = "Slow and heavy. Takes the hits so the guns keep talking.",
            ship = "JetFighter-Var3-Spritesheet", ship_name = "Bulwark",
            stats = { { name = "HULL", percent = 50 }, { name = "SPEED", percent = -20 }, { name = "HANDLING", percent = -15 },
                      { name = "FIRE RATE", percent = 0 } },
            abilities = {},
            kit = "Cannon",
        },
    }
    local card = cards[id]
    card.id, card.name, card.portrait, card.file_number, card.locked = id, name, portrait, file_number, locked
    card.ship_tint = nil
    card.ship_numbers = { { name = "HULL", value = "100" }, { name = "SPEED", value = "320" }, { name = "MOUNTS", value = "2" } }
    card.locked_hint = locked and "Clear wave 5" or ""
    return card
end

pilots = {
    cards = function()
        return {
            pilot_card("rook", "Rook", "Pilot-Rook", 1187, false),
            pilot_card("vex", "Vex", "Pilot-Vex", 2034, false),
            pilot_card("bastion", "Bastion", "Pilot-Bastion", 3310, true),
        }
    end,
}

------------------------------------------------------------------------------------------
-- items: cards as item_card.xml reads them

function sample_item(name, kind, picture, description, stats, spells)
    local lower = kind:lower()
    return {
        name = name,
        kind = kind,
        line = lower,
        fill = lower .. "-fill",
        title_color = lower == "turret" and "cyan" or lower,
        description = description,
        picture = picture,
        stats = stats or {},
        spells = spells,
    }
end

collection = {
    list = function()
        local all = pilots.cards()
        local pilot_entries = {}
        for i, card in ipairs(all) do
            pilot_entries[i] = { name = card.name, state = card.locked and "locked" or "unlocked", detail = card.locked and card.locked_hint or card.description,
                                 picture = card.portrait, tint = card.locked and "#3a4c58ff" or nil, card = card }
        end
        local spark = sample_item("Spark", "Projectile", "Fire-projectile", "A quick bolt of light.",
            { { name = "DAMAGE", value = "6" }, { name = "SPEED", value = "900" }, { name = "MANA", value = "4" } })
        local missile = sample_item("Seeker", "Projectile", "Missile-projectile", "Finds its own way to the nearest enemy.",
            { { name = "DAMAGE", value = "18" }, { name = "MANA", value = "14" } })
        local repeater = sample_item("Repeater", "Turret", "Pinpoint-icon", "Fires its spells in turn, quickly.",
            { { name = "SLOTS", value = "3" }, { name = "DELAY", value = "0.2 s" } },
            { { empty = false, line = "projectile", fill = "projectile-fill", picture = "Fire-projectile", slot_style = "" },
              { empty = true, slot_style = "empty" }, { empty = true, slot_style = "empty" } })
        return {
            tabs = { { key = "pilots", name = "PILOTS" }, { key = "turrets", name = "TURRETS" }, { key = "spells", name = "SPELLS" } },
            pilots = pilot_entries,
            turrets = {
                { name = "Repeater", state = "found", detail = "", item = repeater },
                { name = "Cannon", state = "unlocked", detail = "", item = sample_item("Cannon", "Turret", "Flame-projectile", "Slow, heavy shots.") },
                { name = "Lance", state = "locked", detail = "Kill 200 enemies" },
            },
            spells = {
                { name = "Spark", state = "found", detail = "", item = spark },
                { name = "Seeker", state = "unlocked", detail = "", item = missile },
                { name = "Arc Lance", state = "locked", detail = "Reach wave 10" },
                { name = "Keen Edge", state = "locked", detail = "Clear wave 5 as Vex" },
            },
        }
    end,
}

------------------------------------------------------------------------------------------
-- a save file's record (saves.record), and the numbers a run report shows

function sample_numbers()
    return {
        { name = "Waves cleared", value = 9, format = "plain" },
        { name = "Time survived", value = 14 * 60 + 5, format = "time" },
        { name = "Distance flown", value = 48210, format = "distance" },
        { name = "Scrap gathered", value = 1730, format = "plain" },
        { name = "Shots fired", value = 6408, format = "plain", note = "62% hit" },
    }
end

function sample_kills()
    return {
        { name = "Raider", count = 212, icon = { shape = "sprite", image = "JetFighter-Var2-Spritesheet", tint = "worse" } },
        { name = "Rock", count = 97, icon = { shape = "rock", tint = "text-dim" } },
        { name = "Heavy", count = 31, icon = { shape = "sprite", image = "JetFighter-Var3-Spritesheet", tint = "warn" } },
        { name = "Black hole", count = 2, icon = { shape = "hole" } },
        { name = "Boss", count = 0, icon = { shape = "unknown" } },
    }
end

saves.record = function(i)
    local file = files[i]
    if not file then return nil end
    return {
        name = file.name,
        file_number = 1187,
        created = file.created,
        deaths = 34,
        numbers = sample_numbers(),
        kills = sample_kills(),
        total_kills = 342,
        causes = {
            { name = "Raider", count = 19, icon = { shape = "sprite", image = "JetFighter-Var2-Spritesheet", tint = "worse" } },
            { name = "Rock", count = 9, icon = { shape = "rock", tint = "text-dim" } },
            { name = "Black hole", count = 6, icon = { shape = "hole" } },
        },
        pilots = {
            { name = "Rook", picture = "Pilot-Rook", locked = false, runs = 25, deaths = 23, best_wave = 14, time = 30 * 3600 },
            { name = "Vex", picture = "Pilot-Vex", locked = false, runs = 12, deaths = 11, best_wave = 9, time = 11 * 3600 },
            { name = "Bastion", picture = "Pilot-Bastion", tint = "#3a4c58ff", locked = true, runs = 0, deaths = 0, best_wave = 0, time = 0 },
        },
        runs = {
            { pilot_name = "Rook", wave = 4, score = 3100, kills = 40, time = 300, lost_to = "Rock", ended_at = "2026-12-01" },
            { pilot_name = "Rook", wave = 14, score = 48210, kills = 260, time = 1800, lost_to = "Raider", ended_at = "2026-12-03" },
            { pilot_name = "Vex", wave = 7, score = 12400, kills = 120, time = 700, lost_to = "Black hole", ended_at = "2026-12-08" },
            { pilot_name = "Vex", wave = 9, score = 21480, kills = 180, time = 845, lost_to = "Raider", ended_at = "2026-12-12" },
        },
    }
end

------------------------------------------------------------------------------------------
-- a run: what the run views' buttons ask for

run = {}
for _, name in ipairs({ "buy", "repair", "reroll", "next_wave", "resume", "restart", "main_menu", "toggle_aim", "throw" }) do
    run[name] = function(...) call("run." .. name, ...) end
end
run.move = function(from, to)
    call("run.move", from.collection .. " " .. from.index, to.collection .. " " .. to.index)
    return "Moved (the editor moves nothing).", false
end
run.can_move = function() return true end
run.reactor = {}
for _, name in ipairs({ "show", "place", "take_out", "link", "add_socket", "remove_socket", "buy_link", "buy_socket" }) do
    run.reactor[name] = function(...) call("run.reactor." .. name, ...) end
end
run.reactor.card = function(relic)
    return sample_item(relic, "Water", "Relic-Coolant-Loop", "A relic on the board.", { { name = "FIRE RATE", value = "+22.5%", color = "better" } })
end
run.map = { colors = { "#ffb347", "#7ff3ff", "#6fdc7f", "#ff5f7a", "#b48cff", "#ffd84a", "#4fa8ff", "#f6f1e4" } }
for _, name in ipairs({ "show", "set", "remove" }) do
    run.map[name] = function(...) call("run.map." .. name, ...) end
end
run.map.add = function() note("run.map.add") return nil end
run.map.seen = function() return true end
-- the game draws the explored ground and what lies there; here a box around the middle stands in
run.map.draw = function(g, view, style)
    local w, h = 6000 * view.scale, 4000 * view.scale
    local x, y = view.x + view.w / 2 - view.center_x * view.scale - w / 2, view.y + view.h / 2 - view.center_y * view.scale - h / 2
    local left, top = math.max(view.x, x), math.max(view.y, y)
    g:rect(left, top, math.min(x + w, view.x + view.w) - left, math.min(y + h, view.y + view.h) - top, style.seen)
end
run.card = function(slot)
    return sample_item("Spark", "Projectile", "Fire-projectile", "A quick bolt of light.",
        { { name = "DAMAGE", value = "6" }, { name = "MANA", value = "4" } })
end
