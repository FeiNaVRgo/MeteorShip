-- Turret sprites whose look tells you their stats, the way Noita's wands do. When the
-- turrets load at game start, the game calls draw_turret(id, stats) for every turret whose
-- JSON has no "icon" and uses the sf.Image it returns as the turret's icon and the sprite
-- on its mount (added as the sprite "Turret-<id>"). stats has the turret's stats under
-- their JSON names, defaults filled in. Changes here show after a restart.
--
-- The turret points up and turns around the middle pixel. How each stat shows:
--   spells_per_cast    barrels side by side              (Noita: one tip per spell cast)
--   capacity           barrel length                     (Noita: longer wand, more slots)
--   cast_delay         barrel thickness                  (Noita: wider wand, longer cast delay)
--   shuffle            a gem in the housing = no shuffle, (Noita: rhombic gem = no shuffle)
--                      a dice face = shuffle
--   spread             muzzle flare, wider = more spread; a sight bead when 0 or less
--   recharge_time      cooling fins on the housing's sides: none under 0.45 s, then 1, 2,
--                      and 3 from 2 s; more fins = slower recharge
--   mana_max           length of the mana cell behind the pivot
--   mana_charge_speed  colour of the mana cell: dim navy (slow) to bright cyan (fast)
--   speed_multiplier   copper rails past the muzzle when above 1, longer = faster
-- Looks that say nothing (the housing's material and shape, the gem's colour) come from
-- the turret's id, so two turrets with the same stats still look different, the way
-- Noita's wands come in wood, metal and bone.

local SIZE = 33      -- odd, so the pivot (the sprite's centre) is a whole pixel
local C = SIZE // 2  -- the pivot pixel
local MIN_SIZE = 17  -- the image is cropped around the pivot, but not below this

local OUTLINE = {16, 18, 24}
-- deep, dark, mid, light, highlight
local STEEL = {{30, 34, 42}, {54, 62, 72}, {82, 94, 106}, {118, 134, 148}, {168, 184, 196}}
local GUNMETAL = {{22, 25, 31}, {40, 46, 54}, {62, 71, 81}, {92, 104, 116}, {138, 152, 164}}
local COPPER = {{70, 34, 18}, {130, 66, 32}, {196, 112, 56}, {240, 170, 100}, {255, 222, 170}}
local BEAD = {255, 214, 90}
-- dark, mid, light, sparkle; no blue, that is mana's colour
local GEMS = {
    {{90, 10, 30}, {170, 25, 45}, {235, 70, 80}, {255, 210, 210}},     -- ruby
    {{10, 70, 40}, {25, 140, 70}, {70, 210, 110}, {215, 255, 225}},    -- emerald
    {{110, 60, 0}, {200, 130, 10}, {250, 200, 60}, {255, 246, 205}},   -- topaz
    {{60, 20, 90}, {130, 50, 180}, {200, 120, 240}, {246, 224, 255}},  -- amethyst
}
local DICE_FACE, DICE_PIP = {214, 208, 196}, {36, 32, 40}
-- the mana cell by charge speed, slow to fast: dark, mid, light, glint
local MANA = {
    {{14, 20, 58}, {24, 36, 96}, {38, 56, 134}, {64, 84, 160}},
    {{20, 40, 120}, {36, 80, 190}, {70, 130, 240}, {150, 190, 255}},
    {{30, 90, 190}, {60, 150, 250}, {130, 200, 255}, {225, 242, 255}},
    {{40, 150, 230}, {100, 220, 255}, {190, 250, 255}, {255, 255, 255}},
}
-- housing materials, deep to highlight; nothing blue (mana) or bright red (enemies' tint)
local MATERIALS = {
    STEEL,
    {{48, 30, 18}, {92, 60, 30}, {140, 96, 48}, {188, 140, 78}, {232, 196, 130}},     -- bronze
    {{30, 34, 22}, {54, 62, 38}, {82, 92, 58}, {116, 128, 84}, {164, 176, 124}},      -- olive
    {{62, 54, 44}, {104, 92, 76}, {146, 132, 110}, {184, 170, 142}, {220, 208, 180}}, -- bone
}
local HOUSINGS = {"round", "square", "hex"}
local LIGHT = {-0.55, -0.45, 0.70} -- from the upper left, towards the viewer
local LIGHT_LENGTH = math.sqrt(LIGHT[1] * LIGHT[1] + LIGHT[2] * LIGHT[2] + LIGHT[3] * LIGHT[3])

local function clamp(value, low, high) return math.max(low, math.min(high, value)) end

-- towards zero, as a whole number
local function trunc(value) return value >= 0 and math.floor(value) or math.ceil(value) end

-- a colour of the ramp for an intensity of 0 to 1
local function tone(ramp, intensity)
    return ramp[clamp(math.floor(intensity * #ramp), 0, #ramp - 1) + 1]
end

-- how much light a surface facing (nx, ny, up) gets, 0 to 1
local function lit(nx, ny)
    local nz = math.sqrt(math.max(0.0, 1.0 - nx * nx - ny * ny))
    local dot = (nx * LIGHT[1] + ny * LIGHT[2] + nz * LIGHT[3]) / LIGHT_LENGTH
    return clamp(0.15 + 0.85 * dot, 0.0, 0.999)
end

-- FNV-1a of the id: the same id always gives the same looks
local function seed_of(id)
    local hash = 2166136261
    for i = 1, #id do hash = ((hash ~ id:byte(i)) * 16777619) & 0xffffffff end
    return hash
end

-- Shapes are sets of pixels by key; they may reach past the canvas, which only cuts off
-- what is drawn.
local function key(x, y) return (y + 64) * 256 + (x + 64) end
local function add(shape, x, y) shape[key(x, y)] = {x, y} end

local Canvas = {}
Canvas.__index = Canvas

local function new_canvas() return setmetatable({pixels = {}}, Canvas) end

-- Draws a shape with its own outline over what is there; colour(x, y) colours the inside.
function Canvas:part(shape, colour)
    for _, point in pairs(shape) do
        local x, y = point[1], point[2]
        if x >= 0 and x < SIZE and y >= 0 and y < SIZE then
            local edge = not (shape[key(x + 1, y)] and shape[key(x - 1, y)] and shape[key(x, y + 1)]
                              and shape[key(x, y - 1)])
            self.pixels[key(x, y)] = {x = x, y = y, colour = edge and OUTLINE or colour(x, y)}
        end
    end
end

-- The smallest odd square that holds every pixel with the pivot in its middle: inventory
-- slots fit the whole image, so an empty margin would only shrink the icon.
function Canvas:image()
    local reach = MIN_SIZE // 2
    for _, pixel in pairs(self.pixels) do
        reach = math.max(reach, math.abs(pixel.x - C), math.abs(pixel.y - C))
    end
    local image = sf.Image(2 * reach + 1, 2 * reach + 1)
    for _, pixel in pairs(self.pixels) do
        local colour = pixel.colour
        image:set_pixel(pixel.x - C + reach, pixel.y - C + reach, sf.Color(colour[1], colour[2], colour[3]))
    end
    return image
end

-- What the stats turn into ------------------------------------------------------------

-- outline included, always odd so a barrel can sit on the pivot
local function barrel_width(cast_delay)
    if cast_delay <= 0.05 then return 3 end
    if cast_delay <= 0.25 then return 5 end
    if cast_delay <= 0.5 then return 7 end
    return 9
end

-- how far a barrel sticks out in front of the housing
local function barrel_reach(capacity) return math.min(11, 1 + math.max(1, trunc(capacity))) end

-- extra pixels each side at the muzzle; -1 is a choke
local function muzzle_flare(spread)
    if spread < 0 then return -1 end
    if spread == 0 then return 0 end
    if spread <= 6 then return 1 end
    if spread <= 15 then return 2 end
    return 3
end

local function fin_count(recharge_time)
    for count, limit in ipairs({0.45, 1.0, 2.0}) do
        if recharge_time < limit then return count - 1 end
    end
    return 3
end

-- how far the mana cell sticks out behind the housing
local function mana_reach(mana_max)
    return clamp(trunc(1.5 + 1.5 * math.log(math.max(mana_max, 1) / 50, 2)), 1, 7)
end

local function mana_tier(charge_speed)
    for tier, limit in ipairs({25, 60, 150}) do
        if charge_speed < limit then return tier - 1 end
    end
    return 3
end

local function rail_reach(speed)
    if speed <= 1.05 then return 0 end
    return math.min(5, 1 + math.floor((speed - 1) * 8 + 0.5))
end

-- Drawing -----------------------------------------------------------------------------

local function draw_barrel(canvas, centre, width, tip, flare, bead)
    local half = width // 2
    -- how much wider than the barrel row k (counted from the muzzle) is
    local function extra(k)
        if flare > 0 then return math.max(0, flare - k) end
        return (flare < 0 and k == 0 and half >= 2) and -1 or 0
    end
    local shape = {}
    for y = tip, C do
        local wider = extra(y - tip)
        for x = centre - half - wider, centre + half + wider do add(shape, x, y) end
    end
    canvas:part(shape, function(x, y)
        local k = y - tip
        if k == 0 and math.abs(x - centre) <= math.max(0, half - 1) then return GUNMETAL[1] end -- down the bore
        if bead and x == centre and k == 2 then return BEAD end
        local inner = half - 1 + extra(k) + 0.5
        return tone(GUNMETAL, lit((x - centre) / inner * 0.95, 0.0))
    end)
end

-- the block that holds barrels wider than the housing
local function draw_mantlet(canvas, cluster_half, radius, material)
    local top = C - radius - 1
    local shape = {}
    for y = top, top + 3 do
        for x = C - cluster_half - 1, C + cluster_half + 1 do add(shape, x, y) end
    end
    canvas:part(shape, function(_, y) return y == top + 1 and material[4] or material[3] end)
end

local function draw_rails(canvas, cluster_half, tip, base, reach)
    for _, side in ipairs({-1, 1}) do
        local x = C + side * (cluster_half + 1)
        local shape = {}
        for dx = -1, 1 do
            for y = tip - reach, base - 1 do add(shape, x + dx, y) end
        end
        canvas:part(shape, function(_, y) return y < tip and COPPER[4] or COPPER[3] end)
    end
end

local function housing_shape(style, radius)
    local shape = {}
    for y = C - radius, C + radius do
        for x = C - radius, C + radius do
            local dx, dy = x - C, y - C
            local inside
            if style == "round" then
                inside = dx * dx + dy * dy <= (radius + 0.4) ^ 2
            elseif style == "square" then
                inside = math.abs(dx) + math.abs(dy) < 2 * radius
            else
                inside = math.abs(dx) + math.abs(dy) * 0.5 <= radius + 0.6
            end
            if inside then add(shape, x, y) end
        end
    end
    return shape
end

-- a radiator on each side; fins are two pixels thick so they survive rotation
local function draw_fins(canvas, side_reach, count, material)
    if count == 0 then return end
    local top = C - (3 * count + 1) // 2
    for _, side in ipairs({-1, 1}) do
        for fin = 0, count - 1 do
            local y0 = top + 3 * fin
            local inner, outer = C + side * (side_reach - 2), C + side * (side_reach + 3)
            local shape = {}
            for x = math.min(inner, outer), math.max(inner, outer) do
                for y = y0, y0 + 3 do add(shape, x, y) end
            end
            canvas:part(shape, function(_, y) return y == y0 + 1 and material[4] or material[2] end)
        end
    end
end

local function draw_mana(canvas, radius, reach, tier)
    local bottom = C + radius + reach
    local shape = {}
    for y = C, bottom do
        local half = y == bottom and 1 or 2
        for x = C - half, C + half do add(shape, x, y) end
    end
    local ramp = MANA[tier + 1]
    canvas:part(shape, function(x, y)
        if y == bottom - 1 then return x <= C and STEEL[3] or STEEL[2] end -- the end cap
        if tier >= 2 and x == C - 1 and (y - C) % 4 == 1 then return ramp[4] end
        if x < C then return ramp[3] end
        return x == C and ramp[2] or ramp[1]
    end)
end

local function draw_housing(canvas, style, radius, material)
    canvas:part(housing_shape(style, radius), function(x, y)
        return tone(material, lit((x - C) / (radius + 1) * 0.9, (y - C) / (radius + 1) * 0.9))
    end)
end

local function draw_gem(canvas, size, gem)
    local shape = {}
    for dy = -size, size do
        for dx = -size, size do
            if math.abs(dx) + math.abs(dy) <= size then add(shape, C + dx, C + dy) end
        end
    end
    canvas:part(shape, function(x, y)
        local dx, dy = x - C, y - C
        if dx == 0 and dy == -(size - 1) then return gem[4] end
        local t = -(dx + dy)
        if t > 0 then return gem[3] end
        return t == 0 and gem[2] or gem[1]
    end)
end

local function draw_dice(canvas, size)
    local shape = {}
    for dy = -size, size do
        for dx = -size, size do add(shape, C + dx, C + dy) end
    end
    canvas:part(shape, function(x, y) return (x - C + y - C) % 2 == 0 and DICE_PIP or DICE_FACE end)
end

function draw_turret(id, stats)
    local seed = seed_of(id)
    local style = HOUSINGS[seed % #HOUSINGS + 1]
    local gem = GEMS[(seed // 7) % #GEMS + 1]
    local material = MATERIALS[(seed // 31) % #MATERIALS + 1]

    local barrels = clamp(trunc(stats.spells_per_cast), 1, 5)
    local width = barrel_width(stats.cast_delay)
    while barrels * (width - 1) + 1 > 21 and width > 3 do width = width - 2 end
    local cluster = barrels * (width - 1) + 1
    local radius = 4
    local tip = C - radius - barrel_reach(stats.capacity)
    local flare = muzzle_flare(stats.spread)
    -- a block holds barrels wider than the housing
    local wide = barrels > 1 and cluster // 2 > radius - 2

    local canvas = new_canvas()
    draw_mana(canvas, radius, mana_reach(stats.mana_max), mana_tier(stats.mana_charge_speed))
    local first = C - (cluster - 1) // 2 + width // 2
    for barrel = 0, barrels - 1 do
        draw_barrel(canvas, first + barrel * (width - 1), width, tip, flare, stats.spread <= 0)
    end
    if wide then draw_mantlet(canvas, cluster // 2, radius, material) end
    local rails = rail_reach(stats.speed_multiplier)
    if rails > 0 then
        draw_rails(canvas, cluster // 2 + math.max(0, flare) + (wide and 1 or 0), tip, C - radius, rails)
    end
    draw_fins(canvas, radius, fin_count(stats.recharge_time), material)
    draw_housing(canvas, style, radius, material)
    if stats.shuffle then draw_dice(canvas, 2) else draw_gem(canvas, 2, gem) end
    return canvas:image()
end
