-- Rocks: bodies (CUSTOM_ENTITIES.md, Bodies) with a lumpy outline in one colour, lit
-- from the top left. The ship and enemies bump off them without moving them, shots from
-- both sides hit them, and one with health breaks up when it runs out: it leaves its
-- scrap and splits into smaller rocks that fly apart.
--
-- rock(settings) turns settings into a kind:
--   radius     px at scale 1
--   corners    how many corners its outline has (3 or more)
--   roughness  how jagged it is, 0 round to 1
--   color      {r, g, b}, 0-255
--   glow       how much it glows (0-4), optional
--   health     at scale 1, optional (without, it can't be destroyed). Grows with its
--              area, so with its scale squared
--   scrap      what it leaves when destroyed, at scale 1, also times its scale squared
--   loot       a loot table (assets/loot) it rolls when destroyed, optional
--   split      { into = a rock kind, count = 2, scale = 0.6, min_scale = 0.5 }: it
--              breaks into `count` of `into` at `scale` times its own size, unless they
--              would be smaller than `min_scale`
--   effects    its own effects by action, as in an enemy's JSON
--   name       what the stats screens call it, optional (its id, prettified, without)

-- `color` ({r, g, b}) `brightness` times as bright
local function shade(color, brightness)
    local function channel(value) return math.max(0, math.min(255, math.floor(value * brightness))) end
    return sf.Color(channel(color[1]), channel(color[2]), channel(color[3]))
end

-- `corners` points about `radius` out, going round clockwise on screen, each pulled in by
-- up to `roughness` and shifted a little around. Drawn from math.random, which a body's
-- make draws from its own seed, so the same seed gives the same rock.
local function outline(radius, corners, roughness)
    local points = {}
    local step = 2 * math.pi / corners
    for i = 0, corners - 1 do
        local angle = (i + (math.random() - 0.5) * 0.6) * step
        local distance = radius * (1 - roughness * 0.5 * math.random())
        points[#points + 1] = sf.Vector2f(math.cos(angle) * distance, math.sin(angle) * distance)
    end
    return points
end

local function rock(settings)
    -- the stats screens show it by its name (its id without one) as a rock in its colour
    local kind = { radius = settings.radius, effects = settings.effects,
                   name = settings.name, icon = "rock", icon_color = settings.color }

    function kind.make(body)
        local ecs, entity = body.ecs, body.entity
        local radius = settings.radius * body.scale
        local points = outline(radius, settings.corners, settings.roughness)

        -- a fan from the middle; each corner shaded by how much it faces the top left
        local fan = sf.VertexArray.new(sf.PrimitiveType.TriangleFan)
        fan:append(sf.Vertex.new(sf.Vector2f(0, 0), shade(settings.color, 1.1)))
        for _, point in ipairs(points) do
            local length = math.sqrt(point.x * point.x + point.y * point.y)
            local facing = length > 0 and (point.x * -0.6 + point.y * -0.8) / length or 0
            fan:append(sf.Vertex.new(point, shade(settings.color, 0.75 + 0.3 * facing)))
        end
        fan:append(fan:get_vertex(1))
        local drawable = ecs:add_drawable(entity)
        drawable:set_vertices(fan)
        drawable.glow = settings.glow or 0

        ecs:add_collision_shape(entity):set_vertices(points)
        -- shots hit a square about the size of the rock's body
        local side = radius * 1.25
        ecs:add_hitbox(entity):add_rectangle(OBB2D.new(sf.FloatRect(sf.Vector2f(-side / 2, -side / 2), sf.Vector2f(side, side))))
        ecs:add_bounding_box(entity)
        ecs:add_immovable(entity)
        if settings.health then
            local health = ecs:add_health(entity)
            -- a rock twice as big has four times the rock to get through
            health.max = settings.health * body.scale * body.scale
            health.current = health.max
        end
    end

    function kind.on_death(body)
        local world, ecs = body.world, body.ecs
        local position = body.position
        local scrap = math.floor((settings.scrap or 0) * body.scale * body.scale + 0.5)
        if scrap > 0 then world:spawn_scrap(scrap, position) end
        -- a loot table's roll (assets/loot), better the further out the rock was
        if settings.loot then world:spawn_loot(settings.loot, position) end

        local split = settings.split
        if not split then return end
        local scale = body.scale * (split.scale or 0.6)
        local piece = bodies.kinds[split.into]
        if not piece or scale < (split.min_scale or 0.5) then return end
        local drift = ecs:get_rigidbody(body.entity).velocity
        local count = split.count or 2
        local turn = math.random() * 2 * math.pi
        local offset = (piece.radius or 32) * scale * 0.6
        for i = 0, count - 1 do
            -- spread evenly around, flying apart from where the rock was
            local angle = turn + 2 * math.pi * i / count
            local direction = sf.Vector2f(math.cos(angle), math.sin(angle))
            local made = world:spawn_body(split.into, position + direction * offset, {
                scale = scale,
                rotation = math.random() * 360,
                velocity = drift + direction * (40 + math.random() * 70),
                spin = (math.random() - 0.5) * 120,
            })
            -- a member of the chunk it is in, like the rock was, so it is stored with it
            if made then world.chunks:add_member(made) end
        end
    end

    return kind
end

local CRUMBLE = {
    death = {
        { sound = "explosion", volume = 0.3 },
        { sprite = "Explosion", scale = 1.2 },
    },
}

bodies.define("asteroid", rock {
    radius = 36,
    corners = 10,
    roughness = 0.4,
    color = { 112, 104, 96 },
    health = 30,
    scrap = 1,
    split = { into = "asteroid", count = 2, scale = 0.6, min_scale = 0.6 },
    effects = CRUMBLE,
})

bodies.define("ore_asteroid", rock {
    radius = 36,
    corners = 9,
    roughness = 0.3,
    color = { 168, 138, 70 },
    glow = 0.3,
    health = 50,
    scrap = 5,
    loot = "ore",
    split = { into = "asteroid", count = 2, scale = 0.6, min_scale = 0.6 },
    effects = {
        death = {
            { sound = "explosion", volume = 0.35 },
            { sprite = "Explosion", scale = 1.4 },
        },
    },
})
