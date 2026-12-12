-- What the pilot screen and the collection's pilot file share: a card from pilots.cards made
-- ready for pilot_*.xml, and the two canvases those parts draw (draw_wall, draw_field). Each
-- view's controller hands its onDraw on to these, with self.time its seconds so far:
--     local pilot_parts = require("ui.parts.pilot_parts")
--
-- The screen should feel like a cell, not a showroom: a mugshot wall under a tube light that
-- stutters, a ship drifting alone in a dark field, a file number, few words.

local pilot_parts = {}

local floor, sin, fmod = math.floor, math.sin, math.fmod
local function round(x) return floor(x + 0.5) end

local SILHOUETTE = "#3a4c58ff" -- a locked pilot: a dim shape in the dark
local PORTRAIT = 48 -- the portraits' pixels a side

-- 0xRRGGBBAA with its red, green and blue times `by` (as ui.scale, without a call into C++)
local function scaled(packed, by)
    local r = math.min(255, floor(((packed >> 24) & 0xff) * by))
    local g = math.min(255, floor(((packed >> 16) & 0xff) * by))
    local b = math.min(255, floor(((packed >> 8) & 0xff) * by))
    return (r << 24) | (g << 16) | (b << 8) | (packed & 0xff)
end

local function packed(name) return math.tointeger(ui.color(name)) end
local RULE, SLOT_BORDER, TEXT_DIM, WHITE -- the palette's, as numbers (set up on first use)
local STARS -- a few far stars: where each starts across and down, how fast it drifts, how bright

local function set_up()
    if STARS then return end
    RULE, SLOT_BORDER, TEXT_DIM, WHITE = packed("rule"), packed("slot-border"), packed("text-dim"), packed("white")
    STARS = {}
    for star = 0, 25 do
        STARS[#STARS + 1] = {
            across = ui.hash(star * 2 + 1) % 1000 / 1000,
            down = ui.hash(star * 2 + 2) % 1000 / 1000,
            drift = 2 + star % 4 * 1.5, -- pixels a second
            glow = 0.25 + 0.4 * (ui.hash(star * 7) % 100) / 100,
            speed = 0.4 + 0.23 * (star % 5),
            phase = star,
            side = star % 9 == 0 and 4 or 2,
        }
    end
end

-- what the parts show that pilots.cards leaves to the view
function pilot_parts.prepare(card)
    set_up()
    card.file = string.format("FILE %04d", card.file_number)
    card.lock_style = card.locked and "locked" or ""
    card.record = card.description ~= "" and card.description or "No record."
    card.no_abilities = #card.abilities == 0
    card.ship_color = card.ship_tint and math.tointeger(ui.color(card.ship_tint)) or WHITE
    local rows = {}
    for i, stat in ipairs(card.stats) do
        local percent = stat.percent
        -- one cell for every 5 %, outward from the middle: worse to the left, better to the right
        local lit = math.min(10, (math.abs(percent) + 4) // 5) / 10
        local style = percent == 0 and "same" or percent > 0 and "better" or "worse"
        rows[i] = {
            name = stat.name,
            style = style,
            left = style == "worse" and lit or 0,
            right = style == "better" and lit or 0,
            value = percent == 0 and "-" or string.format("%+d%%", percent),
        }
    end
    card.stat_rows = rows
    return card
end

-- the tube light over the pilot: it hums, and every few seconds it may stutter
local function tube_light(time)
    local tick = floor(time * 15)
    local spell, into = tick // 64, tick % 64 -- a spell is about four seconds
    if ui.hash(spell) % 3 == 0 and into >= 20 and into < 28 and ui.hash(tick) & 1 ~= 0 then
        return 0.35 + 0.3 * (ui.hash(tick + 7) % 100) / 100
    end
    return 0.92 + 0.05 * sin(time * 1.7)
end

-- the wall behind the pilot: a height chart, lit by a tube above, and the mugshot on it
function pilot_parts.draw_wall(self, g, w, h)
    local card = self.model.pilot
    if not card then return end
    set_up()
    local light = tube_light(self.time or 0)
    g:rect(0, 0, w, h, "panel-fill")
    -- the light's pool: a stepped cone, brighter towards the top
    local pool = ui.rgba(127, 243, 255, round(5 * light))
    for step = 0, 5 do
        local width = w * (0.30 + 0.55 * step / 6)
        local top = h * 0.12 * step
        g:rect(round((w - width) / 2), round(top), round(width), h - top, pool)
    end
    local scale = 4
    if card.portrait then scale = math.max(1, math.min(8, floor(math.min((w - 40) / PORTRAIT, (h - 6) / PORTRAIT)))) end
    -- a line every four of the portrait's pixels, a numbered one every twelve
    local cap = g:cap("label")
    local line_color, mark_color = scaled(RULE, light), scaled(SLOT_BORDER, light)
    local line = 1
    while h - line * 4 * scale > 0 do
        local y = round(h - line * 4 * scale)
        local major = line % 3 == 0
        g:rect(0, y, w, 2, major and mark_color or line_color)
        -- numbered where its number clears the wall's top
        if major and y - 4 - cap * 2 > 0 then
            local mark = tostring(110 + line * 10)
            g:text(w - 10 - g:text_width(mark, "label"), y - 4, mark, "label", mark_color)
            g:text(8, y - 4, mark, "label", mark_color)
        end
        line = line + 1
    end
    if card.portrait then
        g:sprite(card.portrait, 0, 0, w, h, card.locked and SILHOUETTE or scaled(WHITE, light), scale, true)
    elseif card.ship then
        g:sprite(card.ship, 0, 0, w, h, card.locked and SILHOUETTE or scaled(card.ship_color, light), scale)
    end
end

-- a dark field with far stars drifting past, and the ship in it, small
function pilot_parts.draw_field(self, g, w, h)
    local card = self.model.pilot
    if not card then return end
    set_up()
    local time = self.time or 0
    g:rect(0, 0, w, h, "background")
    for _, star in ipairs(STARS) do
        local x = fmod(star.across * w + w - fmod(time * star.drift, w), w)
        local y = star.down * h
        local glow = star.glow * (0.75 + 0.25 * sin(time * star.speed + star.phase))
        g:rect(floor(x / 2) * 2, floor(y / 2) * 2, star.side, star.side, scaled(TEXT_DIM, glow))
    end
    if card.ship then
        -- it hangs there, barely moving
        local bob = round(sin(time * 0.8) * 3)
        g:sprite(card.ship, 0, bob, w, h, card.ship_color, 4)
    end
    g:text(10, h - 10, "NO ESCORT ASSIGNED", "label", "slot-border")
end

return pilot_parts
