-- Structures (assets/structures/*.json): things too big for one chunk, laid out once per
-- run by the sector they are in. See CUSTOM_ENTITIES.md, Structures. A plan runs in its
-- sector's own random stream, so the same run seed lays out the same structures. Pieces
-- that reach further than plan.reach from the centre may be dropped.

-- a point at most `radius` from (0, 0), more often towards the middle
local function in_disc(radius)
    local angle = math.random() * 2 * math.pi
    local distance = radius * math.random() ^ 0.75
    return sf.Vector2f(math.cos(angle) * distance, math.sin(angle) * distance)
end

-- A slowly drifting field of rocks of every size, mostly small, a few rich in scrap,
-- with scrap caught between them. Further out it is bigger and denser, and from 4 chunks
-- out pickets wait in it.
function asteroid_field(plan)
    local rock_radius = bodies.kinds.asteroid.radius -- scripts/lua/bodies/rocks.lua
    local radius = math.min(plan.reach * 0.85, 1100 + plan.distance * 60)
    local count = math.min(28 + plan.distance * 2, 60)
    local placed = {}

    -- keeps rocks from being made inside each other
    local function free(position, size)
        for _, other in ipairs(placed) do
            local dx, dy = position.x - other.x, position.y - other.y
            local room = size + other.size
            if dx * dx + dy * dy < room * room then return false end
        end
        return true
    end

    local tries = 0
    while #placed < count and tries < count * 8 do
        tries = tries + 1
        local scale = 0.6 + math.random() ^ 2.5 * 1.8
        local size = rock_radius * scale * 1.1
        local position = plan.center + in_disc(radius)
        if free(position, size) then
            local kind = math.random() < 0.08 and "ore_asteroid" or "asteroid"
            plan:body(kind, position, {
                scale = scale,
                rotation = math.random() * 360,
                velocity = sf.Vector2f((math.random() - 0.5) * 8, (math.random() - 0.5) * 8),
                spin = (math.random() - 0.5) * 30,
            })
            placed[#placed + 1] = { x = position.x, y = position.y, size = size }
        end
    end

    for _ = 1, 4 + math.floor(plan.distance / 2) do
        plan:scrap(3 + math.random(0, 3), plan.center + in_disc(radius * 0.8))
    end

    if plan.distance >= 4 then
        for _ = 1, math.min(1 + math.floor((plan.distance - 4) / 3), 3) do
            plan:enemy("picket", plan.center + in_disc(radius * 0.6))
        end
    end
end
