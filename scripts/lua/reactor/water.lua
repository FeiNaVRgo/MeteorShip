-- What Water's shapes do on the reactor board (assets/reactor/water_*.json): enemies near the ship
-- are slow, a hit on it throws them back, and now and then everything on screen freezes.

local UNDERTOW_REACH = 280 -- px around the ship
local UNDERTOW = 0.3       -- how much slower
local UNDERTOW_MOST = 0.75 -- however strong it is
local UNDERTOW_EVERY = 0.2 -- s between looking who is near

local BREAKER_REACH = 320  -- px the wave goes
local BREAKER_PUSH = 420   -- px/s it gives an enemy

local FREEZE_EVERY = 12    -- s
local FREEZE_TIME = 1.5    -- s

-- calls f(enemy, where it is from the ship, how far) for every enemy within reach
local function each_near(context, reach, f)
    local ecs = context.ecs
    local at = ecs:get_transform(context.ship).position
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:is_entity_alive(enemy) then
            local offset = ecs:get_transform(enemy).position - at
            local distance = offset:length()
            if distance <= reach then f(enemy, offset, distance) end
        end
    end
end

-- the triangle: whoever is near is slow, and a moment after
function undertow(context)
    local state = context.trait.state -- saved with the run
    state.wait = (state.wait or 0) - context.delta_time
    if state.wait > 0 then return end
    state.wait = UNDERTOW_EVERY
    local amount = math.min(UNDERTOW * context.trait.strength, UNDERTOW_MOST)
    each_near(context, UNDERTOW_REACH, function(enemy) context.ecs:slow(enemy, amount, UNDERTOW_EVERY * 2) end)
end

-- the square: a hit on the ship throws those near it back
function breaker(context)
    if context.event.entity ~= context.ship then return end
    local ecs = context.ecs
    each_near(context, BREAKER_REACH, function(enemy, offset, distance)
        if distance == 0 or not ecs:has_rigidbody(enemy) then return end
        local body = ecs:get_rigidbody(enemy)
        body.velocity = body.velocity + offset * (BREAKER_PUSH * context.trait.strength / distance)
    end)
    effects.trigger("breaker", context.ship) -- the ring of the wave (actions.json)
end

-- the hexagon: it waits for someone to freeze, then all of them stop, and their shots
function deep_freeze(context)
    local state = context.trait.state
    state.wait = math.max(0, (state.wait or FREEZE_EVERY) - context.delta_time)
    if state.wait > 0 then return end
    local ecs, world = context.ecs, context.world
    local seconds = FREEZE_TIME * context.trait.strength
    local any = false
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:is_entity_alive(enemy) and world:is_on_screen(ecs:get_transform(enemy).position) then
            any = ecs:slow(enemy, 1, seconds) or any
        end
    end
    if not any then return end
    state.wait = FREEZE_EVERY
    for _, shot in ipairs(ecs:entities_with_projectile()) do
        if ecs:get_projectile(shot).owner ~= context.ship and world:is_on_screen(ecs:get_transform(shot).position) then
            ecs:slow(shot, 1, seconds)
        end
    end
    effects.trigger("deep_freeze", context.ship)
end
