-- The map's options (settings.map, src/game/Saves/SettingsData.h) as rows (option_rows.lua):
-- SETTINGS -> MAP and the map screen's OPTIONS show the same ones.

local map_parts = require("ui.parts.map_parts")

local function percent(v) return string.format("%d%%", math.round(v * 100)) end

local function toggle(label, key, tip, off)
    return { toggle = label, tip = tip, off = off,
             get = function() return settings.map[key] end,
             set = function(on) settings.map[key] = on end }
end

local function slider(label, key, low, high, step, shown, tip, off)
    return { slider = label, min = low, max = high, step = step, shown = shown, tip = tip, off = off,
             get = function() return settings.map[key] end,
             -- (a whole number stays one)
             set = function(v) settings.map[key] = step >= 1 and math.tointeger(math.round(v)) or v end }
end

-- one of a list of { id, name }
local function choice(label, key, list, tip, off, picked)
    return { choice = label, tip = tip, off = off,
             options = function()
                 local names = {}
                 for i, entry in ipairs(list) do names[i] = entry.name end
                 return names
             end,
             get = function()
                 for i, entry in ipairs(list) do
                     if entry.id == settings.map[key] then return i end
                 end
                 return 1
             end,
             set = function(i)
                 settings.map[key] = list[i].id
                 if picked then picked(list[i]) end
             end }
end

local function no_minimap() return not settings.map.minimap end
local function no_beacons() return not (settings.map.waypoints and settings.map.beacons) end

-- each corner, and how far from it the rest of the HUD leaves room
local CORNERS = {
    { id = "top_left", name = "TOP LEFT", x = 16, y = 170 },
    { id = "top_right", name = "TOP RIGHT", x = 276, y = 18 },
    { id = "bottom_left", name = "BOTTOM LEFT", x = 16, y = 24 },
    { id = "bottom_right", name = "BOTTOM RIGHT", x = 16, y = 24 },
}

return {
    { heading = "MINIMAP" },
    toggle("MINIMAP", "minimap", "The small map in a corner of the screen during a run"),
    choice("CORNER", "corner", CORNERS, "On the map screen, drag the minimap to put it anywhere", no_minimap,
           function(corner) settings.map.offset_x, settings.map.offset_y = corner.x, corner.y end),
    choice("SHAPE", "shape", { { id = "square", name = "SQUARE" }, { id = "round", name = "ROUND" } }, nil, no_minimap),
    slider("SIZE", "size", 120, 480, 10, function(v) return math.round(v) .. " PX" end, nil, no_minimap),
    slider("ZOOM", "zoom", 1, map_parts.ZOOMS, 1, function(v) return math.round(v) .. "/" .. map_parts.ZOOMS end,
           "How much of space it shows; there are keys for it too", no_minimap),
    slider("BACKGROUND", "opacity", 0, 1, 0.05, percent, "How much of space shows through it", no_minimap),
    toggle("TURN WITH SHIP", "turn", "The way the ship flies is up, instead of north", no_minimap),
    toggle("COMPASS", "compass", "N, E, S and W on its edge", no_minimap),
    toggle("COORDINATES", "readout", "Where the ship is, under the minimap", no_minimap),
    { heading = "LOOK" },
    choice("COLOURS", "theme", map_parts.THEMES),
    slider("MARK SIZE", "mark_size", 0.5, 2, 0.1, percent, "How big the ship, enemies, loot and icons are drawn"),
    toggle("GRID", "grid"),
    toggle("COLOURED GROUND", "regions", "The space around a structure has its colour"),
    { heading = "SHOW" },
    toggle("ENEMIES", "enemies"),
    toggle("ROCKS", "rocks", "As they were when you last saw them"),
    toggle("LOOT", "loot", "Scrap and items, as you last saw them"),
    toggle("GRAVITY", "pull", "How far black holes pull"),
    toggle("LANDMARKS", "landmarks", "What you have found so far, and where the run started"),
    toggle("NAMES", "names", "Written next to landmarks and waypoints on the map screen"),
    { heading = "WAYPOINTS" },
    toggle("WAYPOINTS", "waypoints"),
    toggle("IN SPACE", "beacons", "Markers over the waypoints themselves, or at the screen's edge towards them",
           function() return not settings.map.waypoints end),
    toggle("DISTANCE", "distances", "How far away each is", no_beacons),
    { heading = "MAP SCREEN" },
    toggle("PAUSE THE RUN", "pause", "The run stands still while the map screen is open"),
}
