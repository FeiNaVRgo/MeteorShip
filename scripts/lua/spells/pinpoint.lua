-- Pinpoint of Light (assets/entities/spells/pinpoint_of_light.json): a white-hot point that
-- passes through everything, burning whatever it is inside every step, and goes off in a
-- small blast where its life runs out. Its friendly fire hurts anyone, the shooter too once
-- the beam has flown clear of it.
--
-- How it looks: the point is the projectile's sprite with the pinpoint_speck material (it
-- flickers, and swells just before it goes off; set on "launch" in the JSON). Behind it runs
-- a thin white line: a ribbon this script rebuilds every frame from where the point has
-- been, on an entity of its own, drawn with the pinpoint_trail shader. When the point is
-- gone, the line shrinks into where it ended. The blast is the JSON's "explode" effects.

local SPEED_VARIANCE = 50 / 850 -- either side of its speed: 800-900 px/s from the JSON's 850
local LIFE_VARIANCE = 7 / 60    -- s either side of its life: 83-97 steps from the JSON's 1.5 s
local BLAST_RADIUS = 20         -- px, plus whatever radius the modifiers before it add
local BLAST_DAMAGE = 10
local SHOOTER_GRACE = 6 / 60    -- s before it can hit whoever fired it

local LINE_TIME = 0.1           -- s: the line runs back to where the point was this long ago
local LINE_WIDTH = 4            -- px at the head; the shader keeps the white-hot middle thinner
local LINE_TAPER = 0.6          -- how much thinner its tail end is, 0-1
local LINE_GLOW = 4
local LINE_SHADER = "pinpoint_trail"
local WHITE = sf.Color(255, 255, 255, 255)

-- the beams in flight, so the hit handler below can skip everything else quickly
local beams = {}
-- the lines being drawn (line -> true), and each flying beam's line
local lines = {}
local line_of = {}

-- friendly fire: anyone with health, except the shooter while the beam is leaving it
local function may_hit(ecs, shot, target)
    local projectile = ecs:get_projectile(shot)
    if target == projectile.owner then return projectile.age >= SHOOTER_GRACE end
    return true
end

local function vary(value, variance)
    return value * (1 + (math.random() * 2 - 1) * variance)
end

-- A line is where its beam has been: points (oldest first) with the beam's age at each.
-- Its clock is the beam's age, which stands still while the game is paused; once the beam
-- is gone it runs on with the frames.
local function start_line(ecs, shot)
    local position = ecs:get_transform(shot).position
    local age = ecs:get_projectile(shot).age
    local line = { beam = shot, clock = age, points = { { x = position.x, y = position.y, t = age } } }
    lines[line] = true
    line_of[shot] = line
end

local function add_point(line, x, y, t)
    local points = line.points
    if t > line.clock then
        points[#points + 1] = { x = x, y = y, t = t }
        line.clock = t
    else
        points[#points].x, points[#points].y = x, y
    end
end

local function end_line(line)
    if line.beam ~= nil then line_of[line.beam] = nil end
    line.beam = nil
end

local function remove_line(ecs, line)
    end_line(line)
    lines[line] = nil
    if line.entity ~= nil and ecs:is_entity_alive(line.entity) then ecs:destroy_entity(line.entity) end
end

-- the entity that draws it: a glowing ribbon of vertices, through the line shader
local function make_line_entity(ecs)
    local entity = ecs:create_entity()
    ecs:add_transform(entity)
    ecs:add_drawable(entity).glow = LINE_GLOW
    effects.material(entity, LINE_SHADER)
    ecs:state(entity).pinpoint_line = true
    return entity
end

-- A strip two vertices wide along the points. Texture coordinates tell the shader where
-- each vertex is: x from the head (0) to the tail end (1), y from one edge to the other.
local function draw_line(ecs, line)
    local points = line.points
    local count = #points
    local strip = sf.VertexArray.new(sf.PrimitiveType.TriangleStrip)
    for i = 1, count do
        local before, after = points[math.max(i - 1, 1)], points[math.min(i + 1, count)]
        local dx, dy = after.x - before.x, after.y - before.y
        local length = math.sqrt(dx * dx + dy * dy)
        if length > 0.001 then
            local point = points[i]
            local along = math.min(1, (line.clock - point.t) / LINE_TIME)
            local half = LINE_WIDTH * 0.5 * (1 - LINE_TAPER * along) / length
            local nx, ny = -dy * half, dx * half
            local left = sf.Vertex.new(sf.Vector2f(point.x + nx, point.y + ny), WHITE)
            left.tex_coords = sf.Vector2f(along, 0)
            local right = sf.Vertex.new(sf.Vector2f(point.x - nx, point.y - ny), WHITE)
            right.tex_coords = sf.Vector2f(along, 1)
            strip:append(left)
            strip:append(right)
        end
    end
    ecs:get_drawable(line.entity):set_vertices(strip)
end

local function update_line(ecs, line, dt)
    local beam = line.beam
    if beam ~= nil and ecs:is_entity_alive(beam) and ecs:has_projectile(beam) then
        local position = ecs:get_transform(beam).position
        add_point(line, position.x, position.y, ecs:get_projectile(beam).age)
    else
        -- the beam is gone (it went off, or flew out of the world without on_death)
        end_line(line)
        line.clock = line.clock + dt
    end

    -- forget where it was longer ago than the line reaches; it ends between two points
    local points = line.points
    local cutoff = line.clock - LINE_TIME
    while #points >= 2 and points[2].t <= cutoff do table.remove(points, 1) end
    if #points >= 2 and points[1].t < cutoff then
        local a, b = points[1], points[2]
        local k = (cutoff - a.t) / (b.t - a.t)
        points[1] = { x = a.x + (b.x - a.x) * k, y = a.y + (b.y - a.y) * k, t = cutoff }
    end
    if line.beam == nil and (#points < 2 or points[#points].t <= cutoff) then
        remove_line(ecs, line)
        return
    end

    if line.entity == nil then
        -- made here rather than when the beam is fired, outside the systems' updates
        line.entity = make_line_entity(ecs)
    elseif not ecs:is_entity_alive(line.entity) then
        -- the world was cleared (a new run)
        lines[line] = nil
        end_line(line)
        return
    end
    draw_line(ecs, line)
end

effects.every_frame(function(dt)
    if next(lines) == nil then return end
    local world = game.world
    if world == nil then return end
    local ecs = world.ecs
    for line in pairs(lines) do update_line(ecs, line, dt) end
end)

function pinpoint_on_init(context)
    local ecs = context.world.ecs
    local shot = context.projectile_entity
    -- beams removed without on_death (a restart) are forgotten here
    for beam in pairs(beams) do
        if not ecs:is_entity_alive(beam) then beams[beam] = nil end
    end
    beams[shot] = true

    local projectile = ecs:get_projectile(shot)
    projectile.life_time = projectile.life_time + (math.random() * 2 - 1) * LIFE_VARIANCE
    local body = ecs:get_rigidbody(shot)
    body.velocity = body.velocity * vary(1, SPEED_VARIANCE) -- keeps speed modifiers

    -- An explosive modifier's radius grows the blast at the end instead of making every
    -- pass through an enemy explode (the engine blasts on each hit of a spell with a radius).
    local damage = ecs:get_damage_amount(shot)
    local state = ecs:state(shot)
    state.pinpoint_blast = BLAST_RADIUS + damage.radius
    state.pinpoint_touched = {}
    damage.radius = 0

    start_line(ecs, shot)
end

-- the engine never lets a shot hit its shooter; this one can, after the grace
function pinpoint_can_hit(context)
    local ecs = context.world.ecs
    if context.target_entity == ecs:get_projectile(context.projectile_entity).owner then
        return may_hit(ecs, context.projectile_entity, context.target_entity)
    end
end

-- The engine only lands a shot's damage on the first step of each contact, once per
-- target. Hit events come every step two hitboxes overlap, so the rest of the burn (the
-- spell's damage again, every step it stays inside) is dealt from here.
game.event_handler:on_hit_detected(function(event)
    if next(beams) == nil then return end
    local shot, target = event.first, event.second
    if not beams[shot] then shot, target = target, shot end
    if not beams[shot] then return end
    local world = game.world
    if world == nil then return end
    local ecs = world.ecs
    if not ecs:is_entity_alive(shot) or not ecs:has_projectile(shot) then
        beams[shot] = nil
        return
    end
    if not ecs:is_entity_alive(target) or not ecs:has_health(target) or not may_hit(ecs, shot, target) then
        return
    end
    local touched = ecs:state(shot).pinpoint_touched
    if touched == nil then return end
    if not touched[target] then
        -- the first step of the first contact is the engine's hit (crits, modifiers, sparks)
        touched[target] = true
        return
    end
    local damage = ecs:get_damage_amount(shot)
    ecs:damage(target, damage.amount, shot, damage.type)
end)

-- the speck goes off where the beam ends
function pinpoint_on_death(context)
    local world = context.world
    local ecs = world.ecs
    local shot = context.projectile_entity
    beams[shot] = nil
    if not ecs:has_transform(shot) then return end
    local centre = ecs:get_transform(shot).position
    local line = line_of[shot]
    if line ~= nil then
        add_point(line, centre.x, centre.y, ecs:get_projectile(shot).age)
        end_line(line)
    end
    local radius = ecs:state(shot).pinpoint_blast or BLAST_RADIUS
    for _, entity in ipairs(world.quadtree:query_radius(radius, centre)) do
        if entity ~= shot and ecs:is_entity_alive(entity) and ecs:has_health(entity)
            and may_hit(ecs, shot, entity) then
            ecs:damage(entity, BLAST_DAMAGE, shot, ComponentDamageType.Explosion)
        end
    end
    if ecs:is_entity_alive(shot) then effects.trigger("explode", shot, centre.x, centre.y) end
end

-- F5 runs this file again with empty tables. The lines drawn before would stay on screen
-- with nothing to update or remove them, so they go, and the beams still flying are taken
-- up again (their burn and a new line).
do
    local world = game.world
    if world ~= nil then
        local ecs = world.ecs
        for _, entity in ipairs(ecs:entities_with_drawable()) do
            if ecs:get_drawable(entity):has_vertices() and not ecs:has_projectile(entity)
                and ecs:state(entity).pinpoint_line then
                ecs:destroy_entity(entity)
            end
        end
        for _, shot in ipairs(ecs:entities_with_projectile()) do
            if ecs:state(shot).pinpoint_touched ~= nil then
                beams[shot] = true
                start_line(ecs, shot)
            end
        end
    end
end
