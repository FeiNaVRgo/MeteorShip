-- The run's map as the minimap (scripts/lua/ui/minimap.lua) and the map screen (map.lua) draw it.
--     local map = require("ui.parts.map_parts")
--
-- The game draws the ground, the grid and what lies in space (run.map.draw); this gives it the
-- colours and draws the rest over it: the ship, enemies, landmarks, waypoints, the frame and
-- the compass. What is shown, and how, is settings.map (Settings -> MAP, or the map screen's
-- OPTIONS; map_options.lua has their rows).
--
-- To add a set of colours, add an entry to THEMES. To give a structure an icon of its own,
-- name one in its file ("map_icon") and draw it in ICONS.

local stats = require("ui.parts.stats")

local parts = {}

local floor, round, max, min, abs = math.floor, math.round, math.max, math.min, math.abs

-- Each set of colours, in the order Settings lists them:
--   back      space nobody has been to          seen     space the ship has seen
--   grid      lines between chunks              sectors  lines between sectors
--   frame     around the minimap                text, dim   writing
--   ship, enemy, scrap, item, pull (how far a black hole reaches), start
--   shade     what is drawn around writing and marks, so they stand out
--   rock      every rock in one colour; without it each kind has its own (its icon_color)
--   ground    how strongly a structure's colour tints the ground it covers (0 to 1)
parts.THEMES = {
    { id = "holo", name = "HOLO", back = "#03060a", seen = "#0d2a35", grid = "#0f2b36", sectors = "#1a4c5c", frame = "#1d5d70",
      text = "#e6f6fa", dim = "#6f9aa6", shade = "#03060a", ship = "#7ff3ff", enemy = "#ff5f7a", scrap = "#ffd84a", item = "#ff7ab6",
      pull = "#ff8c42", start = "#e6f6fa", ground = 0.2 },
    { id = "radar", name = "RADAR", back = "#010602", seen = "#08240e", grid = "#0f3d19", sectors = "#1c6b2d", frame = "#2f9a47",
      text = "#c6ffd0", dim = "#4f9a60", shade = "#010602", ship = "#c6ffd0", enemy = "#ffe14a", scrap = "#8dff6b", item = "#ffffff",
      pull = "#3fd35f", start = "#c6ffd0", rock = "#3f9a55", ground = 0.12 },
    { id = "amber", name = "AMBER", back = "#080400", seen = "#2b1803", grid = "#472a08", sectors = "#7a4a10", frame = "#a8671a",
      text = "#ffe3b0", dim = "#b08040", shade = "#080400", ship = "#fff2d0", enemy = "#ff5a3c", scrap = "#ffd84a", item = "#ff9ad0",
      pull = "#ff8c42", start = "#ffe3b0", rock = "#a8752e", ground = 0.15 },
    { id = "blueprint", name = "BLUEPRINT", back = "#081a3a", seen = "#12346b", grid = "#24508f", sectors = "#4a7cc0", frame = "#8fb8ee",
      text = "#ffffff", dim = "#a8c4ea", shade = "#081a3a", ship = "#ffffff", enemy = "#ff8a80", scrap = "#ffe082", item = "#f8bbd0",
      pull = "#ffffff", start = "#ffffff", rock = "#8fb0dc", ground = 0.18 },
    { id = "paper", name = "PAPER", back = "#8d7a55", seen = "#d8c69a", grid = "#c0ab7c", sectors = "#a08a5c", frame = "#5a4526",
      text = "#33230f", dim = "#6b5632", shade = "#e8dab4", ship = "#9c1f1f", enemy = "#c22f2f", scrap = "#a06a00", item = "#8a2f78",
      pull = "#8c4a1e", start = "#33230f", rock = "#7d6a4a", ground = 0.25 },
    { id = "mono", name = "MONO", back = "#060606", seen = "#262626", grid = "#383838", sectors = "#5a5a5a", frame = "#8a8a8a",
      text = "#f2f2f2", dim = "#8a8a8a", shade = "#060606", ship = "#ffffff", enemy = "#ffffff", scrap = "#c8c8c8", item = "#e8e8e8",
      pull = "#9a9a9a", start = "#f2f2f2", rock = "#7c7c7c", ground = 0.1 },
}

-- how much of space the minimap shows from edge to edge, by its zoom (settings.map.zoom)
local RANGES = { 24000, 16000, 11000, 7500, 5000, 3500, 2400, 1600 }
parts.ZOOMS = #RANGES

-- ---- colours ----

local themes = {} -- each theme's colours as numbers, made when it is first used

local function theme_of(id)
    if themes[id] then return themes[id] end
    local found = parts.THEMES[1]
    for _, theme in ipairs(parts.THEMES) do
        if theme.id == id then found = theme end
    end
    local colors = { ground = found.ground }
    for name, value in pairs(found) do
        if type(value) == "string" and value:sub(1, 1) == "#" then colors[name] = ui.color(value) end
    end
    themes[id] = colors
    return colors
end

function parts.theme() return theme_of(settings.map.theme) end

-- `color` ("#rrggbb" or a number) laid over `under` (a number), `by` of it (0 to 1)
local function mixed(under, color, by)
    local over = type(color) == "number" and color or ui.color(color)
    local function channel(shift)
        local a, b = floor(under / shift) % 256, floor(over / shift) % 256
        return floor(a + (b - a) * by + 0.5)
    end
    return ui.rgba(channel(2 ^ 24), channel(2 ^ 16), channel(2 ^ 8))
end

-- How run.map.draw draws the ground and what lies on it, by the settings. Made again only when
-- one of them has changed, or a landmark was found.
local made = {}
local function style_of(model, opacity)
    local o = settings.map
    local key = table.concat({ o.theme, tostring(o.grid), tostring(o.regions), tostring(o.rocks), tostring(o.loot), tostring(o.pull),
                               o.mark_size, opacity, #model.landmarks }, " ")
    if made.key == key then return made.style end
    local colors = theme_of(o.theme)
    local style = { seen = ui.fade(colors.seen, opacity), mark_size = o.mark_size, marks = {}, regions = {},
                    grid = o.grid and ui.fade(colors.grid, opacity) or nil, sectors = o.grid and ui.fade(colors.sectors, opacity) or nil,
                    pull = o.pull and ui.fade(colors.pull, 0.8) or nil }
    if o.regions then
        for _, landmark in ipairs(model.landmarks) do
            if landmark.color then style.regions[landmark.id] = ui.fade(mixed(colors.seen, landmark.color, colors.ground), opacity) end
        end
    end
    -- every kind of body scripts have defined: a hole as a hole, anything else as a rock
    for id, kind in pairs(bodies and bodies.kinds or {}) do
        local own = kind.icon_color and ui.rgba(kind.icon_color[1], kind.icon_color[2], kind.icon_color[3]) or colors.dim
        if kind.icon == "hole" then
            style.marks[id] = { shape = "hole", color = own, least = 3 }
        elseif o.rocks then
            style.marks[id] = { shape = "disc", color = colors.rock or own, least = 1 }
        end
    end
    if o.loot then
        style.marks.scrap = { shape = "diamond", color = colors.scrap, least = 2 }
        style.marks.item = { shape = "diamond", color = colors.item, least = 3 }
    end
    made = { key = key, style = style }
    return style
end

-- ---- places ----

-- a place in space on the map, and back. `view` is what run.map.draw takes.
local function to_map(view, x, y)
    local dx, dy = (x - view.center_x) * view.scale, (y - view.center_y) * view.scale
    local turn = math.rad(view.turn)
    local cos, sin = math.cos(turn), math.sin(turn)
    return view.x + view.w / 2 + dx * cos + dy * sin, view.y + view.h / 2 - dx * sin + dy * cos
end
parts.to_map = to_map

function parts.to_world(view, x, y)
    return view.center_x + (x - view.x - view.w / 2) / view.scale, view.center_y + (y - view.y - view.h / 2) / view.scale
end

-- whether a point is on the map, `margin` px from its edge
local function inside(view, x, y, margin)
    if view.round then
        local dx, dy, r = x - view.x - view.w / 2, y - view.y - view.h / 2, view.w / 2 - margin
        return dx * dx + dy * dy <= r * r
    end
    return x >= view.x + margin and y >= view.y + margin and x <= view.x + view.w - margin and y <= view.y + view.h - margin
end

-- the point on the way from the map's middle to (x, y) that is still on it
local function held_inside(view, x, y, margin)
    if inside(view, x, y, margin) then return x, y, false end
    local mx, my = view.x + view.w / 2, view.y + view.h / 2
    local dx, dy = x - mx, y - my
    local part
    if view.round then
        part = (view.w / 2 - margin) / math.sqrt(dx * dx + dy * dy)
    else
        part = min(dx ~= 0 and (view.w / 2 - margin) / abs(dx) or math.huge, dy ~= 0 and (view.h / 2 - margin) / abs(dy) or math.huge)
    end
    return mx + dx * part, my + dy * part, true
end

-- "X 1,240  Y -300": metres east and north of where the run started
function parts.place_text(model, x, y)
    return "X " .. stats.thousands(x - model.start.x) .. "  Y " .. stats.thousands(model.start.y - y)
end

function parts.distance_text(model, place)
    if not model.ship.present then return "" end
    local dx, dy = place.x - model.ship.x, place.y - model.ship.y
    return stats.formatted(math.sqrt(dx * dx + dy * dy), "distance")
end

-- ---- marks ----

local function diamond(g, x, y, size, color)
    g:triangle(x - size, y, x, y - size, x + size, y, color)
    g:triangle(x - size, y, x + size, y, x, y + size, color)
end

-- pointing where `turn` (degrees, 0 up, clockwise) says
local function arrow(g, x, y, size, turn, color, shade)
    local angle = math.rad(turn)
    local cos, sin = math.cos(angle), math.sin(angle)
    local function at(px, py) return x + px * cos - py * sin, y + px * sin + py * cos end
    local function shape(s, c)
        local tx, ty = at(0, -s)
        local lx, ly = at(-s * 0.75, s * 0.8)
        local nx, ny = at(0, s * 0.35)
        local rx, ry = at(s * 0.75, s * 0.8)
        g:triangle(tx, ty, nx, ny, lx, ly, c)
        g:triangle(tx, ty, rx, ry, nx, ny, c)
    end
    if shade then shape(size + 3, shade) end
    shape(size, color)
end

local function waypoint_mark(g, x, y, size, color, shade)
    diamond(g, x, y, size + 2, shade)
    diamond(g, x, y, size, color)
    if size >= 5 then diamond(g, x, y, size * 0.4, shade) end
end

-- writing with its middle at x, on something dark or light enough to read it on
local function label(g, x, baseline, text, font, color, shade)
    local width = g:text_width(text, font)
    local left = round(x - width / 2)
    g:rect(left - 3, baseline - g:cap(font) - 3, width + 6, g:cap(font) + 6, ui.fade(shade, 0.7))
    g:text(left, baseline, text, font, color)
end

-- what stands for a landmark, by its "map_icon", about `s` px each way
local ICONS = {
    rock = function(g, x, y, s, color, shade)
        g:disc(x, y, s + 2, shade)
        g:disc(x - s * 0.25, y + s * 0.2, s * 0.7, color, 1)
        g:disc(x + s * 0.55, y - s * 0.45, s * 0.42, color, 1)
    end,
    hole = function(g, x, y, s, color, shade)
        g:disc(x, y, s + 2, shade)
        g:ring(x, y, s, color, max(2, s * 0.3), 1)
    end,
    start = function(g, x, y, s, color, shade)
        g:rect(x - s - 1, y - s - 1, 2 * s + 2, 2 * s + 2, shade)
        g:outline(x - s, y - s, 2 * s, 2 * s, color, 2)
        g:rect(x - 1, y - 1, 2, 2, color)
    end,
}
local function plain_icon(g, x, y, s, color, shade) waypoint_mark(g, x, y, s, color, shade) end

-- everything over the ground. `screen`: on the map screen, which has room for names and shows
-- every waypoint; the minimap keeps those out of its reach at its edge.
local function draw_marks(g, model, view, screen)
    local o, colors = settings.map, parts.theme()
    local size = o.mark_size
    local names = screen and o.names

    -- what the window shows
    if view.turn == 0 and model.view_w then
        local w, h = model.view_w * view.scale, model.view_h * view.scale
        local x, y = to_map(view, model.camera.x, model.camera.y)
        if w < view.w * 0.7 and h < view.h * 0.7 and inside(view, x - w / 2, y - h / 2, 0) and inside(view, x + w / 2, y + h / 2, 0) then
            g:outline(round(x - w / 2), round(y - h / 2), round(w), round(h), ui.fade(colors.dim, 0.5), 1)
        end
    end

    if o.landmarks then
        local x, y = to_map(view, model.start.x, model.start.y)
        if inside(view, x, y, 6) then
            ICONS.start(g, round(x), round(y), round(4 * size), colors.start, colors.shade)
            if names then label(g, x, y + 10 * size + 14, "Start", "small", colors.text, colors.shade) end
        end
        for _, landmark in ipairs(model.landmarks) do
            x, y = to_map(view, landmark.x, landmark.y)
            if inside(view, x, y, 8) then
                local draw = ICONS[landmark.icon] or plain_icon
                draw(g, round(x), round(y), 6 * size, landmark.color or colors.text, colors.shade)
                if names then label(g, x, y + 10 * size + 14, landmark.name, "small", colors.text, colors.shade) end
            end
        end
    end

    if o.enemies then
        for _, enemy in ipairs(model.enemies) do
            local x, y = to_map(view, enemy.x, enemy.y)
            -- the more hull, the bigger
            local half = (enemy.hull >= 300 and 4 or enemy.hull >= 60 and 2.5 or 1.5) * size
            if inside(view, x, y, half) then
                g:rect(x - half - 1, y - half - 1, 2 * half + 2, 2 * half + 2, colors.shade)
                g:rect(x - half, y - half, 2 * half, 2 * half, colors.enemy)
            end
        end
    end

    if o.waypoints then
        for _, waypoint in ipairs(model.waypoints) do
            local x, y = to_map(view, waypoint.x, waypoint.y)
            if screen then
                if inside(view, x, y, 0) then
                    local color = waypoint.shown and waypoint.color or ui.fade(ui.color(waypoint.color), 0.45)
                    local picked = waypoint.index == model.selected
                    waypoint_mark(g, x, y, (picked and 9 or 6) * size, color, colors.shade)
                    if names or picked then
                        label(g, x, y - 10 * size - 4, waypoint.name, "small", waypoint.shown and colors.text or colors.dim, colors.shade)
                    end
                end
            elseif waypoint.shown then
                -- one further out waits at the edge, smaller
                local held
                x, y, held = held_inside(view, x, y, 6)
                waypoint_mark(g, x, y, (held and 3 or 5) * size, waypoint.color, colors.shade)
            end
        end
    end

    if model.ship.present then
        local x, y = to_map(view, model.ship.x, model.ship.y)
        if inside(view, x, y, 0) then arrow(g, x, y, 7 * size, model.ship.turn - view.turn, colors.ship, colors.shade) end
    end
end

-- ---- the minimap ----

local READOUT = 20 -- how tall the line under it is

-- where it is in a window w by h: its left, its top and its size
function parts.minimap_box(model, w, h)
    local o = settings.map
    local size = max(60, min(o.size, w - 8, h - 8 - READOUT))
    local tall = size + (o.readout and READOUT or 0)
    local x = o.corner:find("left") and o.offset_x or w - o.offset_x - size
    local y = o.corner:find("top") and o.offset_y or h - o.offset_y - tall
    -- out from under the shop and the loadout
    if model.shop_left and x + size > model.shop_left - 12 and y + tall > 200 then x = model.shop_left - 12 - size end
    if model.loadout_right and x < model.loadout_right + 12 then x = model.loadout_right + 12 end
    -- (the compass's letters stand out over its edge)
    local rim = o.compass and 10 or 4
    return round(max(rim, min(x, w - size - rim))), round(max(rim, min(y, h - tall - 4))), size
end

local COMPASS = { { "N", 0, -1 }, { "E", 1, 0 }, { "S", 0, 1 }, { "W", -1, 0 } }

function parts.draw_minimap(g, model, w, h)
    local o, colors = settings.map, parts.theme()
    local x, y, size = parts.minimap_box(model, w, h)
    local middle = model.ship.present and model.ship or model.camera
    local view = { x = x, y = y, w = size, h = size, center_x = middle.x, center_y = middle.y,
                   scale = size / RANGES[max(1, min(o.zoom, #RANGES))], turn = o.turn and model.ship.present and model.ship.turn or 0,
                   round = o.shape == "round", pixel = 2 }
    local cx, cy, r = x + size / 2, y + size / 2, size / 2
    local back = ui.fade(colors.back, o.opacity)
    if view.round then g:disc(cx, cy, r, back) else g:rect(x, y, size, size, back) end
    run.map.draw(g, view, style_of(model, o.opacity))
    draw_marks(g, model, view, false)
    if view.round then g:ring(cx, cy, r + 2, colors.frame, 3) else g:outline(x - 2, y - 2, size + 4, size + 4, colors.frame, 2) end

    if o.compass then
        for _, side in ipairs(COMPASS) do
            local lx, ly = to_map(view, view.center_x + side[2] * 1e6, view.center_y + side[3] * 1e6)
            lx, ly = held_inside(view, lx, ly, 0)
            local width = g:text_width(side[1], "label")
            g:rect(round(lx - width / 2) - 2, round(ly) - 7, width + 4, 14, colors.shade)
            g:text(round(lx - width / 2), round(ly) + 5, side[1], "label", side[1] == "N" and colors.ship or colors.dim)
        end
    end
    if o.readout then
        local baseline = y + size + READOUT - 3
        g:rect(x - 2, y + size + (o.compass and 7 or 4), size + 4, READOUT - 4, ui.fade(colors.shade, 0.6))
        local input = controls.input("map")
        local key = input and controls.label(input) or ""
        g:text(x + 3, baseline, key, "label-bold", colors.ship)
        local text = parts.place_text(model, middle.x, middle.y)
        g:text(x + size - 3 - g:text_width(text, "number"), baseline, text, "number", colors.text)
    end
end

-- keeps it where it was let go: the window's nearest corner, and how far from it
function parts.place_minimap(x, y, w, h)
    local o = settings.map
    local tall = o.size + (o.readout and READOUT or 0)
    local left, top = x + o.size / 2 < w / 2, y + tall / 2 < h / 2
    o.corner = (top and "top" or "bottom") .. (left and "_left" or "_right")
    o.offset_x = max(0, round(left and x or w - x - o.size))
    o.offset_y = max(0, round(top and y or h - y - tall))
end

-- ---- waypoints in space ----

-- Where a marker waits for a waypoint out of sight: on the way to it from the window's middle,
-- this far from the edges, and off the rest of the HUD (the wave, the turrets, the status column)
local EDGE, UNDER_WAVE, UNDER_TURRETS, UNDER_STATUS = 34, 104, 186, 244

local function beacon_place(x, y, w, h)
    local mx, my = w / 2, h / 2
    local left, top, right, bottom = EDGE, UNDER_WAVE, w - EDGE, h - EDGE
    if x >= left and x <= right and y >= top and y <= bottom then return x, y, false end
    local dx, dy = x - mx, y - my
    local across = dx < 0 and (left - mx) / dx or dx > 0 and (right - mx) / dx or math.huge
    local down = dy < 0 and (top - my) / dy or dy > 0 and (bottom - my) / dy or math.huge
    local part = max(0, min(across, down))
    x, y = mx + dx * part, my + dy * part
    if x < 260 then y = max(y, UNDER_TURRETS) elseif x > w - 270 then y = max(y, UNDER_STATUS) end
    return x, y, true
end

function parts.draw_beacons(g, model, w, h)
    local o, colors = settings.map, theme_of("holo") -- (over space, whatever the map's colours are)
    if not (o.waypoints and o.beacons) then return end
    for _, waypoint in ipairs(model.waypoints) do
        if waypoint.shown then
            local dx, dy = waypoint.x - model.camera.x, waypoint.y - model.camera.y
            local x, y, away = beacon_place(w / 2 + dx, h / 2 + dy, w, h)
            x, y = round(x), round(y)
            local below = y < h / 2 -- its writing, on the side that is on the window
            if away then
                arrow(g, x, y, 9, math.deg(math.atan(dx, -dy)), waypoint.color, colors.shade)
            else
                waypoint_mark(g, x, y, 7, waypoint.color, colors.shade)
            end
            local lines = { waypoint.name }
            if o.distances and model.ship.present then lines[2] = parts.distance_text(model, waypoint) end
            local baseline = below and y + 26 or y - 16 - (#lines - 1) * 15
            for i, line in ipairs(lines) do
                local half = g:text_width(line, "small") / 2 + 6
                label(g, max(half, min(x, w - half)), baseline + (i - 1) * 15, line, "small", i == 1 and waypoint.color or colors.text, colors.shade)
            end
        end
    end
end

-- ---- the map screen ----

-- the whole map; `view` as run.map.draw takes it
function parts.draw_map(g, model, view)
    local colors = parts.theme()
    g:rect(view.x, view.y, view.w, view.h, colors.back)
    run.map.draw(g, view, style_of(model, 1))
    draw_marks(g, model, view, true)
end

-- how long a stretch of space is on it, in the corner at (x, y): about 120 px of a round number
function parts.draw_scale(g, view, x, y)
    local colors = parts.theme()
    local length = 100
    for _, step in ipairs({ 200, 500, 1000, 2000, 5000, 10000, 20000, 50000 }) do
        if step * view.scale <= 160 then length = step end
    end
    local width = round(length * view.scale)
    g:rect(x - 1, y - 7, width + 2, 9, colors.shade)
    g:rect(x, y - 1, width, 2, colors.text)
    g:rect(x, y - 6, 2, 6, colors.text)
    g:rect(x + width - 2, y - 6, 2, 6, colors.text)
    label(g, x + width / 2, y - 11, stats.formatted(length, "distance"), "label", colors.text, colors.shade)
end

-- the waypoint, or else the landmark, within reach of a point on the map
function parts.at(model, view, x, y)
    local reach = 12 * max(1, settings.map.mark_size)
    local function nearest(list)
        local best, best_distance
        for _, place in ipairs(list) do
            local px, py = to_map(view, place.x, place.y)
            local distance = math.sqrt((px - x) ^ 2 + (py - y) ^ 2)
            if distance <= reach and (not best or distance < best_distance) then best, best_distance = place, distance end
        end
        return best
    end
    local waypoint = settings.map.waypoints and nearest(model.waypoints) or nil
    return waypoint, not waypoint and settings.map.landmarks and nearest(model.landmarks) or nil
end

return parts
