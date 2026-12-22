-- Black holes: bodies (CUSTOM_ENTITIES.md, Bodies) put together from
--   a GravityWell   the pull: everything around falls towards it
--   a Horizon       its radius swallows whatever crosses it
--   a GravityLens   the stars behind it bend
--   a picture       a square drawn under everything else by the black_hole shader
--                   (SHADERS.md), whose texture coordinates count horizon radii
-- black_hole(settings) turns settings into a kind:
--   radius   px at scale 1: the horizon, which is also the edge of the black disk
--   size     how far its picture reaches, in radii; keep the disk's `outer` inside it
--   glow     how much the disk blooms (0-4). Blooming draws the picture a second time,
--            and the shader is costly, so the shipped holes use their own halo instead
--   gravity  { strength = px/s² at the horizon, reach = px at scale 1, falloff = 1,
--              enemies_only = true for one that leaves everything but enemies alone }
--   horizon  false for one that swallows nothing
--   lens     { radius = where it bends starlight to, reach = where the bending stops },
--            both in radii; nil for none
--   light    { color = {r, g, b}, radius = px at scale 1, intensity, flicker }, optional
--   look     the black_hole shader's uniforms: tilt, inner, outer, hotColor, coolColor,
--            ringColor, brightness, ring, spin, arms, twist, armStrength, turbulence,
--            beaming, halo
--   effects  its own effects by action; its "swallow" list is used for what it swallows
--   name     what the stats screens call it, optional (its id, prettified, without)
-- Each hole gets the seed its body was made with, so no two swirl alike. Things made at a
-- scale grow with it: the horizon, the reach and the light (the strength at the horizon
-- stays, so a bigger hole pulls harder at the same distance).

-- a square `size` radii out each way, its texture coordinates counting radii too; the
-- body's Transform scales a radius up to the horizon in px
local function picture(size)
    local square = sf.VertexArray.new(sf.PrimitiveType.TriangleStrip)
    for _, corner in ipairs({ { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }) do
        local at = sf.Vector2f(corner[1] * size, corner[2] * size)
        local vertex = sf.Vertex.new(at, sf.Color(255, 255, 255))
        vertex.tex_coords = at
        square:append(vertex)
    end
    return square
end

local function black_hole(settings)
    local lens_reach = settings.lens and settings.lens.reach or 0
    -- how far it reaches at scale 1, for the chunks a structure's piece covers
    local kind = {
        radius = settings.radius * math.max(settings.size, lens_reach),
        effects = settings.effects,
        -- a script may grow it (kind.resize), so it is stored whole, not made again
        keep_whole = true,
        -- the stats screens show it by its name (its id without one) as a ring of its light
        name = settings.name,
        icon = "hole",
        icon_color = settings.light and settings.light.color or { 255, 170, 100 },
    }

    -- its pull at that scale, as a GravityWell: also for a structure laying out what
    -- circles it (well:orbit_speed(distance))
    function kind.gravity(scale)
        local well = GravityWell.new()
        well.radius = settings.radius * scale
        well.strength = settings.gravity.strength
        well.reach = settings.gravity.reach * scale
        well.falloff = settings.gravity.falloff or 1
        well.enemies_only = settings.gravity.enemies_only or false
        return well
    end

    -- a new horizon for a hole of this kind: the pull, the swallowing, the lens and the
    -- picture all go by it
    function kind.resize(ecs, entity, radius)
        ecs:get_gravity_well(entity).radius = radius
        ecs:get_transform(entity).scale = sf.Vector2f(radius, radius)
    end

    function kind.make(body)
        local ecs, entity = body.ecs, body.entity
        local made = kind.gravity(body.scale)
        local well = ecs:add_gravity_well(entity)
        well.strength = made.strength
        well.reach = made.reach
        well.falloff = made.falloff
        well.enemies_only = made.enemies_only
        if settings.horizon ~= false then ecs:add_horizon(entity) end
        if settings.lens then
            local lens = ecs:add_gravity_lens(entity)
            lens.radius = settings.lens.radius
            lens.reach = settings.lens.reach
        end

        local drawable = ecs:add_drawable(entity)
        drawable:set_vertices(picture(settings.size))
        drawable.glow = settings.glow or 0
        drawable.layer = -1 -- under the ships
        kind.resize(ecs, entity, made.radius)
        local uniforms = { size = settings.size, seed = (body.seed % 100000) / 1000 }
        for name, value in pairs(settings.look or {}) do uniforms[name] = value end
        effects.material(entity, "black_hole", { uniforms = uniforms })

        if settings.light then
            local light = ecs:add_light(entity)
            local color = settings.light.color
            light.color = sf.Color(color[1], color[2], color[3])
            light.radius = settings.light.radius * body.scale
            light.intensity = settings.light.intensity or 1
            light.flicker = settings.light.flicker or 0
        end
    end

    return kind
end

-- an ordinary one: an amber disk seen nearly from above
bodies.define("black_hole", black_hole {
    radius = 56,
    size = 5,
    glow = 0,
    gravity = { strength = 800, reach = 1400, falloff = 1 },
    lens = { radius = 2.2, reach = 6 },
    light = { color = { 255, 170, 100 }, radius = 520, intensity = 0.45 },
    look = {
        tilt = 0.35, inner = 1.2, outer = 4.2,
        hotColor = { 1.0, 0.92, 0.78 }, coolColor = { 1.0, 0.42, 0.12 },
        brightness = 1.6, spin = 0.8, arms = 2, twist = 3.0,
    },
})

-- a big, blazing one, its blue-white disk tipped well over so its far side arches above
-- it; pulls hard and far
bodies.define("quasar", black_hole {
    radius = 72,
    size = 6,
    glow = 0,
    gravity = { strength = 900, reach = 2000, falloff = 1 },
    lens = { radius = 2.6, reach = 6.5 },
    light = { color = { 150, 190, 255 }, radius = 900, intensity = 0.7, flicker = 0.08 },
    look = {
        tilt = 1.15, inner = 1.15, outer = 5.0,
        hotColor = { 0.85, 0.93, 1.0 }, coolColor = { 0.35, 0.5, 1.0 }, ringColor = { 0.8, 0.9, 1.0 },
        brightness = 1.8, ring = 0.9, spin = 1.4, arms = 3, twist = 2.0, armStrength = 0.25,
        beaming = 3.5, halo = 0.5,
    },
    effects = {
        swallow = {
            { light = { color = { 160, 200, 255 }, radius = 260, intensity = 2.4, fade = "linear" }, duration = 0.5 },
            { screen = "chromatic", duration = 0.35, uniforms = { strength = 0.006 } },
        },
    },
})

-- one with little left to eat: a thin, faint red disk seen from above, easy to miss
-- until it has you; weak far out, steep close in
bodies.define("starved_hole", black_hole {
    radius = 44,
    size = 4,
    glow = 0,
    gravity = { strength = 1600, reach = 1100, falloff = 1.5 },
    lens = { radius = 2.0, reach = 5.5 },
    light = { color = { 255, 90, 60 }, radius = 260, intensity = 0.5 },
    look = {
        tilt = 0.1, inner = 1.35, outer = 2.9,
        hotColor = { 1.0, 0.55, 0.35 }, coolColor = { 0.6, 0.08, 0.05 }, ringColor = { 1.0, 0.6, 0.45 },
        brightness = 1.1, ring = 0.45, spin = -0.6, arms = 0, turbulence = 0.9, halo = 0.15,
    },
})

-- a small violet one the ship makes (Cosmic's hexagon, scripts/lua/reactor/cosmic.lua): only enemies
-- feel it, and nothing is swallowed. Whoever makes one also ends it.
bodies.define("rift", black_hole {
    radius = 26,
    size = 5,
    glow = 0,
    horizon = false,
    gravity = { strength = 1500, reach = 430, falloff = 0.5, enemies_only = true },
    lens = { radius = 2.4, reach = 6 },
    light = { color = { 170, 120, 255 }, radius = 330, intensity = 0.9 },
    look = {
        tilt = 0.25, inner = 1.2, outer = 4.2,
        hotColor = { 0.92, 0.85, 1.0 }, coolColor = { 0.5, 0.25, 1.0 }, ringColor = { 0.85, 0.75, 1.0 },
        brightness = 1.7, spin = 2.2, arms = 3, twist = 3.5,
    },
})
