-- What Cosmic's shapes do on the reactor board (assets/reactor/cosmic_*.json): scrap comes from far
-- away (the triangle's file says that by itself), enemy shots bend around the ship, and now and then
-- a small black hole opens among the enemies. It is a body of its own, "rift"
-- (scripts/lua/bodies/black_holes.lua), which only enemies feel.

local BEND_REACH = 190   -- px around the ship
local BEND = 1100        -- px/s² sideways

local RIFT_EVERY = 15    -- s
local RIFT_TIME = 4      -- s
local RIFT_HURTS = 130   -- px from its middle
local RIFT_DAMAGE = 16   -- a second
local RIFT_HIT = 0.5     -- s between its hits
local RIFT_CROWD = 260   -- px: it opens where the most enemies are this close to each other

-- the square: each shot near the ship and coming closer is pushed to the side it passes on. It
-- keeps its speed.
function bend(context)
    local ecs, ship = context.ecs, context.ship
    local at = ecs:get_transform(ship).position
    for _, shot in ipairs(ecs:entities_with_projectile()) do
        local transform = ecs:get_transform(shot)
        local offset = transform.position - at
        if offset:length() <= BEND_REACH and ecs:get_projectile(shot).owner ~= ship and ecs:has_rigidbody(shot) then
            local body = ecs:get_rigidbody(shot)
            local velocity = body.velocity
            local speed = velocity:length()
            if speed > 1 and velocity.x * offset.x + velocity.y * offset.y < 0 then
                local side = sf.Vector2f(-velocity.y / speed, velocity.x / speed)
                local passes = side.x * offset.x + side.y * offset.y
                if passes < 0 then side = side * -1 end
                velocity = velocity + side * (BEND * context.trait.strength * context.delta_time)
                velocity = velocity * (speed / velocity:length())
                body.velocity = velocity
                transform.rotation = sf.radians(math.atan(velocity.x, -velocity.y)) -- its nose is up in its picture
            end
        end
    end
end

-- the enemies on screen and where they are
local function on_screen(context)
    local ecs, seen = context.ecs, {}
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:is_entity_alive(enemy) and ecs:get_health(enemy).current > 0 then
            local position = ecs:get_transform(enemy).position
            if context.world:is_on_screen(position) then seen[#seen + 1] = { entity = enemy, position = position } end
        end
    end
    return seen
end

-- the middle of the biggest crowd
local function crowd(enemies)
    local best, most = nil, 0
    for _, one in ipairs(enemies) do
        local sum, count = sf.Vector2f(0, 0), 0
        for _, other in ipairs(enemies) do
            if (other.position - one.position):length() <= RIFT_CROWD then sum, count = sum + other.position, count + 1 end
        end
        if count > most then best, most = sum * (1 / count), count end
    end
    return best
end

-- the hexagon. While one is open its place is in the trait's state, so it goes on hurting after a
-- run is carried on, though the hole itself isn't saved.
function rift(context)
    local state, ecs = context.trait.state, context.ecs
    if state.left then
        state.left, state.hit = state.left - context.delta_time, state.hit - context.delta_time
        if state.hit <= 0 then
            state.hit = state.hit + RIFT_HIT
            local middle = sf.Vector2f(state.x, state.y)
            for _, enemy in ipairs(ecs:entities_with_enemy()) do
                if ecs:is_entity_alive(enemy) and (ecs:get_transform(enemy).position - middle):length() <= RIFT_HURTS then
                    ecs:damage(enemy, RIFT_DAMAGE * RIFT_HIT * context.trait.strength, context.ship, DamageType.Gravity)
                end
            end
        end
        if state.left <= 0 then state.left, state.hit, state.x, state.y = nil, nil, nil, nil end
        return
    end
    state.wait = math.max(0, (state.wait or RIFT_EVERY) - context.delta_time)
    if state.wait > 0 then return end
    local middle = crowd(on_screen(context))
    if not middle then return end -- it waits for someone
    state.wait, state.left, state.hit = RIFT_EVERY, RIFT_TIME, RIFT_HIT
    state.x, state.y = middle.x, middle.y
    local hole = context.world:spawn_body("rift", middle)
    if hole then
        -- its light runs out with it, and takes it along
        local light = ecs:get_light(hole)
        light.duration, light.remove_entity, light.fade = RIFT_TIME, true, LightFade.None
    end
    effects.trigger("rift", nil, middle.x, middle.y)
end
