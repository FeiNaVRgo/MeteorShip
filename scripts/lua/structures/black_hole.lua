-- A black hole (scripts/lua/bodies/black_holes.lua) and what it has caught: rocks circling it
-- and scrap lying where it is risky to fetch. See CUSTOM_ENTITIES.md, Structures and
-- Black holes. The plan runs in its sector's own random stream, so a run seed always
-- lays out the same holes.

-- which kind of hole, by weight, from how many chunks out
local KINDS = {
    { id = "black_hole", weight = 3, min_distance = 0 },
    { id = "starved_hole", weight = 2, min_distance = 0 },
    { id = "quasar", weight = 1, min_distance = 6 },
}

local function pick_kind(distance)
    local total = 0
    for _, kind in ipairs(KINDS) do
        if distance >= kind.min_distance then total = total + kind.weight end
    end
    local roll = math.random() * total
    for _, kind in ipairs(KINDS) do
        if distance >= kind.min_distance then
            if roll < kind.weight then return kind.id end
            roll = roll - kind.weight
        end
    end
    return KINDS[1].id
end

local function direction(angle)
    return sf.Vector2f(math.cos(angle), math.sin(angle))
end

function black_hole(plan)
    -- bigger further out
    local scale = math.min(0.8 + math.random() * 0.5 + plan.distance * 0.03, 1.8)
    local kind = plan:body(pick_kind(plan.distance), plan.center, { scale = scale, rotation = math.random() * 360 })
    -- its pull, as it will be made: radius, reach, orbit_speed...
    local hole = kind.gravity(scale)

    -- rocks going round it, all the same way. Slower than a circle swings them in closer
    -- on the far side of their path, never quite in.
    local turn = math.random() < 0.5 and 1 or -1
    local from = hole.radius * 4
    local to = math.min(hole.reach * 0.6, plan.reach * 0.8)
    for _ = 1, math.min(10 + plan.distance, 22) do
        local distance = from + (to - from) * math.random() ^ 0.8
        local out = direction(math.random() * 2 * math.pi)
        local across = sf.Vector2f(-out.y, out.x) * turn
        plan:body("asteroid", plan.center + out * distance, {
            scale = 0.5 + math.random() * 0.8,
            rotation = math.random() * 360,
            velocity = across * (hole:orbit_speed(distance) * (0.8 + math.random() * 0.2)),
            spin = (math.random() - 0.5) * 60,
        })
    end

    -- scrap lying still close in, for whoever dares fly near enough
    for _ = 1, 3 + math.floor(plan.distance / 3) do
        local distance = hole.radius * (3 + math.random() * 5)
        plan:scrap(4 + math.random(0, 4), plan.center + direction(math.random() * 2 * math.pi) * distance)
    end
end
