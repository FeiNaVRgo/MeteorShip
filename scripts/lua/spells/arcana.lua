-- Hooks for the spells in assets/entities/spells. Every spell file that names a function
-- here has "script": "scripts/lua/spells/arcana.lua".

-- the angle (radians) a direction points at, and the rotation a sprite needs to face it
-- (sprites have their nose at -y)
local function heading_of(v) return math.atan(v.y, v.x) end
local function face(ecs, entity, v)
    if ecs:has_transform(entity) and v:length() > 0 then
        ecs:get_transform(entity).rotation = sf.radians(math.atan(v.x, -v.y))
    end
end

-- the side a projectile fights for: "enemy", "player", or nil once its shooter is gone
local function side_of(ecs, projectile)
    local owner = ecs:get_projectile(projectile).owner
    if not ecs:is_entity_alive(owner) then return nil end
    return ecs:has_enemy(owner) and "enemy" or "player"
end

------------------------------------------------------------------------------------------
-- Rebound (ricochet_shard, rebound_charm): bounce off whatever it hits, up to 3 times

local MAX_BOUNCES = 3

function rebound_on_collision(context)
    local ecs = context.world.ecs
    local shot = context.projectile_entity
    local state = ecs:state(shot)
    local left = state.bounces_left or MAX_BOUNCES
    local n = context.hit_normal
    if left <= 0 or (n.x == 0 and n.y == 0) then return "destroy" end
    state.bounces_left = left - 1
    local body = ecs:get_rigidbody(shot)
    local v = body.velocity
    local along = v.x * n.x + v.y * n.y
    if along < 0 then
        v = v - n * (2 * along) -- reflect off the target's surface
        body.velocity = v
        face(ecs, shot, v)
    end
    return "keep"
end

------------------------------------------------------------------------------------------
-- Seeking (seeker_missile, seeking_charm, enemy_seeker): turn towards a target in flight

local TURN_RATE = 3.2 -- radians per second

function seek_on_update(context)
    local world = context.world
    local ecs = world.ecs
    local shot = context.projectile_entity
    if not ecs:has_rigidbody(shot) then return end
    local position = ecs:get_transform(shot).position
    local side = side_of(ecs, shot)
    if side == nil then return end -- its shooter is gone: fly straight on
    local target
    if side == "enemy" then
        target = ecs:entities_with_player()[1]
        if target and (not ecs:has_health(target) or ecs:get_health(target).dead) then target = nil end
    else
        target = world:nearest_enemy(position, false)
    end
    if target == nil or not ecs:has_transform(target) then return end

    local body = ecs:get_rigidbody(shot)
    local v = body.velocity
    local speed = v:length()
    if speed == 0 then return end
    local wanted = heading_of(ecs:get_transform(target).position - position)
    local current = heading_of(v)
    local turn = (wanted - current + math.pi) % (2 * math.pi) - math.pi
    local step = TURN_RATE * context.delta_time
    local heading = current + math.max(-step, math.min(step, turn))
    v = sf.Vector2f(math.cos(heading), math.sin(heading)) * speed
    body.velocity = v
    face(ecs, shot, v)
end

------------------------------------------------------------------------------------------
-- Chill (rime_shard): the target loses most of its speed, and is slow and shows blue for a moment

function chill_on_collision(context)
    local ecs = context.world.ecs
    local target = context.target_entity
    if target == nil or not ecs:is_entity_alive(target) then return end
    if ecs:has_rigidbody(target) then
        local body = ecs:get_rigidbody(target)
        body.velocity = body.velocity * 0.15
        ecs:slow(target, 0.3, 0.5)
    end
    if ecs:has_drawable(target) then
        local tint = ecs:add_tint(target)
        tint.color = sf.Color(130, 200, 255)
        tint.time_left = 0.5
        tint.glow = 0.6
    end
end

------------------------------------------------------------------------------------------
-- Leech (leech_charm): a fifth of the damage heals whoever fired it

function leech_on_damage(context)
    local ecs = context.world.ecs
    local owner = ecs:get_projectile(context.projectile_entity).owner
    if ecs:is_entity_alive(owner) and ecs:has_health(owner) then
        ecs:get_health(owner):heal(context.amount * 0.2)
    end
end

------------------------------------------------------------------------------------------
-- Fan (fan_cast): the shots spread evenly over 40 degrees

function fan_formation(count, base)
    local spread = math.rad(40)
    local angles = {}
    for i = 1, count do
        angles[i] = base + (i - (count + 1) / 2) * spread / math.max(count - 1, 1)
    end
    return angles
end

------------------------------------------------------------------------------------------
-- Utility spells

-- phase_step: jump 150 px along the aim, untouchable for a moment
function phase_step(context)
    local ecs = context.world.ecs
    local ship = context.owner
    if not ecs:is_entity_alive(ship) or not ecs:has_transform(ship) then return end
    local transform = ecs:get_transform(ship)
    local from = transform.position
    local to = from + sf.Vector2f(math.cos(context.aim_angle), math.sin(context.aim_angle)) * 150
    transform.position = to
    if ecs:has_health(ship) then
        local health = ecs:get_health(ship)
        health.invulnerable_for = math.max(health.invulnerable_for, 0.25)
    end
    effects.flash(from.x, from.y, { color = { 160, 120, 255 }, radius = 90, intensity = 1.4, duration = 0.2 })
    effects.flash(to.x, to.y, { color = { 160, 120, 255 }, radius = 110, intensity = 1.8, duration = 0.25 })
    effects.sound("pickup", 0.4)
end

-- mend: patch the hull up by 12
function mend(context)
    local ecs = context.world.ecs
    local ship = context.owner
    if not ecs:is_entity_alive(ship) or not ecs:has_health(ship) then return end
    ecs:get_health(ship):heal(12)
    local at = ecs:get_transform(ship).position
    effects.flash(at.x, at.y, { color = { 120, 255, 150 }, radius = 120, intensity = 1.5, duration = 0.4, fade = "linear" })
    effects.sound("pickup", 0.5)
end
