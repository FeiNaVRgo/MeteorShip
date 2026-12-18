-- Chunk generators (assets/chunks/*.json): scrap left lying in space, some of it guarded.
-- See CUSTOM_ENTITIES.md, Chunk generators. A generator runs once per chunk, in the
-- chunk's own random stream, so math.random makes the same chunk for the same run seed.
-- Make things with chunk:spawn_* (or chunk:add_member) so they are the chunk's members: they
-- stay frozen while the chunk is only loaded, and are stored with it as they were left.

-- `pieces` pieces of scrap worth about `total` between them, around `center`
local function scatter_scrap(chunk, center, pieces, total)
    local each = math.max(1, math.floor(total / pieces + 0.5))
    for _ = 1, pieces do
        local angle = math.random() * 2 * math.pi
        local radius = 12 + math.random() * 60
        chunk:spawn_scrap(each, center + sf.Vector2f(math.cos(angle) * radius, math.sin(angle) * radius))
    end
end

-- A few pieces drifting together; more, and worth more, further from the start.
function scrap_cache(chunk)
    local pieces = math.min(3 + math.floor(chunk.distance / 2), 7)
    local total = 10 + chunk.distance * 3 + math.random(0, 6)
    scatter_scrap(chunk, chunk:random_point(160), pieces, total)
end

-- A bigger cache with pickets holding station around it (they come out when the ship
-- gets close), and from 5 chunks out a warden with them.
function picket_post(chunk)
    local center = chunk:random_point(240)
    scatter_scrap(chunk, center, 6, 24 + chunk.distance * 4)
    local guards = math.min(2 + math.floor(chunk.distance / 3), 5)
    local turn = math.random() * 2 * math.pi
    for i = 1, guards do
        local angle = turn + i / guards * 2 * math.pi
        chunk:spawn_enemy("picket", center + sf.Vector2f(math.cos(angle) * 140, math.sin(angle) * 140))
    end
    if chunk.distance >= 5 then
        chunk:spawn_enemy("warden", center)
    end
end
