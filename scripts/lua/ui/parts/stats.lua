-- What the stats screens share (the run report, a save file's record): numbers as they are
-- written there, the ease they count up with, tally marks scratched in fives, and the icon of
-- an enemy kind or a cause of death. The drawing functions take the `g` a Canvas's onDraw gets.
--     local stats = require("ui.parts.stats")
--
-- Both screens should read like a file kept on a prisoner rather than a scoreboard: a
-- mugshot, a stamp, kills and losses scratched into the wall in fives, numbers that tick up
-- one line at a time in the dark.

local stats = {}

local floor, max, min, sqrt = math.floor, math.max, math.min, math.sqrt
local function round(x) return floor(x + 0.5) end

stats.SILHOUETTE = "#3a4c58ff" -- an unknown kind: a dim shape in the dark
stats.CHALK = "#96acb4ff"      -- marks scratched into the wall
stats.BLOOD = "#c8465cff"      -- the stamp, once it has settled

-- 0 to 1, fast at first and settling at the end
function stats.ease(t)
    t = max(0, min(1, t))
    return 1 - (1 - t) ^ 3
end

-- 12345 -> "12,345"
function stats.thousands(value)
    local whole = round(value)
    local digits = tostring(math.abs(whole))
    local at = #digits - 3
    while at > 0 do
        digits = digits:sub(1, at) .. "," .. digits:sub(at + 1)
        at = at - 3
    end
    return whole < 0 and "-" .. digits or digits
end

-- "12:34" under an hour, "3h 05m" from there
function stats.long_time(seconds)
    local total = floor(max(0, seconds))
    if total < 3600 then return string.format("%d:%02d", total // 60, total % 60) end
    return string.format("%dh %02dm", total // 3600, total // 60 % 60)
end

-- a number as its format writes it ("plain", "time", "distance": a world pixel is a metre)
function stats.formatted(value, format)
    if format == "time" then return stats.long_time(value) end
    if format == "distance" then
        if value < 1000 then return stats.thousands(value) .. " M" end
        if value < 100000 then return string.format("%.1f KM", value / 1000) end
        return stats.thousands(value / 1000) .. " KM"
    end
    return stats.thousands(value)
end

-- the parts joined by " · ", leaving out the last ones until the line fits `width`
function stats.fitting(g, font, parts, width)
    for count = #parts, 1, -1 do
        local line = table.concat(parts, "  \u{b7}  ", 1, count)
        if count == 1 or g:text_width(line, font) <= width then return line end
    end
    return ""
end

-- ---- tally marks: four upright, the fifth across them ----

local MARK_PITCH, GROUP_PITCH = 5, 26 -- from one upright to the next; from one group to the next

-- how many marks fit in that space, in lines `height` tall and `gap` apart
function stats.capacity(width, height, mark_height, gap)
    local groups = max(0, floor((width + GROUP_PITCH - 4 * MARK_PITCH) / GROUP_PITCH))
    local lines = max(0, floor((height + gap) / (mark_height + gap)))
    return groups * 5 * lines
end

-- scratched by hand: no two the same length (the same every frame)
local NOISE = {}
local function noise(mark)
    local value = NOISE[mark]
    if not value then
        value = ui.hash(mark * 7 + 11)
        NOISE[mark] = value
    end
    return value
end

-- `count` marks from (x, top), `height` tall, wrapping onto new lines `gap` apart past
-- `right`; returns how many fit above `bottom`
function stats.tally(g, x, top, right, bottom, height, gap, count, color)
    local per_line = stats.capacity(right - x, height, height, gap)
    if per_line <= 0 then return 0 end
    local drawn = 0
    for mark = 0, count - 1 do
        local line_top = top + mark // per_line * (height + gap)
        if line_top + height > bottom + 0.5 then break end
        local in_line = mark % per_line
        local group_x = x + in_line // 5 * GROUP_PITCH
        local stroke = in_line % 5
        local n = noise(mark)
        if stroke < 4 then
            g:rect(group_x + stroke * MARK_PITCH, line_top + (n >> 4) % 2 * 2, 2, height - n % 3 * 2, color)
        else
            g:line(group_x - 3, line_top + height - 3, group_x + 3 * MARK_PITCH + 5, line_top + 3, 2, color)
        end
        drawn = drawn + 1
    end
    return drawn
end

-- ---- icons ----

-- 0xRRGGBBAA with its red, green and blue times `by` (as ui.scale, without a call into C++)
local function scaled(packed, by)
    local r = min(255, floor(((packed >> 24) & 0xff) * by))
    local g = min(255, floor(((packed >> 16) & 0xff) * by))
    local b = min(255, floor(((packed >> 8) & 0xff) * by))
    return (r << 24) | (g << 16) | (b << 8) | (packed & 0xff)
end
stats.scaled = scaled

local PACKED = {}
local function packed(color)
    local value = PACKED[color]
    if not value then
        value = math.tointeger(ui.color(color))
        PACKED[color] = value
    end
    return value
end
stats.packed = packed

local BITES = {} -- how much each row of a rock is bitten off
local function bite(row)
    local value = BITES[row]
    if not value then
        value = 0.22 * (ui.hash(row // 4 + 3) % 100) / 100
        BITES[row] = value
    end
    return value
end

-- an icon (StatIcons.h: shape "sprite", "rock", "hole" or "unknown", image, tint) in the box;
-- `dark` shows it as an unknown shape
function stats.icon(g, icon, x, y, w, h, dark)
    local tint = packed(dark and stats.SILHOUETTE or icon.tint or "#ffffffff")
    local cx, cy = round(x + w / 2), round(y + h / 2)
    local radius = max(4, floor(min(w, h) * 0.34 / 2) * 2)
    local shape = icon.shape
    if shape == "sprite" and icon.image then
        g:sprite(icon.image, x, y, w, h, tint)
        return
    end
    if shape == "rock" then
        -- a lumpy disc in rows of two pixels, lit from the top left
        for row = -radius, radius - 1, 2 do
            local across = sqrt(max(0, radius * radius - (row + 1) * (row + 1)))
            local half = round(across * (1 - bite(row + radius)) / 2) * 2
            if half > 0 then
                local light = row < 0 and 1 or 0.72
                g:rect(cx - half, cy + row, half, 2, scaled(tint, light))
                g:rect(cx, cy + row, half, 2, scaled(tint, light * 0.85))
            end
        end
        return
    end
    if shape == "hole" then
        -- a flattened ring of light round a black middle
        local reach = radius * 0.55
        local row = -reach
        while row < reach do
            local t = (row + 1) / reach
            local half = round(radius * sqrt(max(0, 1 - t * t)) / 2) * 2
            g:rect(cx - half, cy + row, 2 * half, 2, scaled(tint, 0.55 + 0.45 * (1 - math.abs(t))))
            row = row + 2
        end
        local core = round(radius * 0.5 / 2) * 2
        for r = -core, core - 1, 2 do
            local t = (r + 1) / core
            local half = round(core * sqrt(max(0, 1 - t * t)) / 2) * 2
            g:rect(cx - half, cy + r, 2 * half, 2, "background")
        end
        return
    end
    -- nothing to show: a dashed box with a question mark
    local side = round(min(w, h) * 0.7)
    local mx, my = round(cx - side / 2), round(cy - side / 2)
    g:dashed(mx, my, side, side, dark and "rule" or "slot-border")
    local width, cap = g:text_width("?", "label-bold"), g:cap("label-bold")
    g:text(mx + round((side - width) / 2), my + round((side + cap) / 2), "?", "label-bold", dark and "slot-border" or "label")
end

return stats
