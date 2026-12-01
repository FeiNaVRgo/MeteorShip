-- An example ship controller: the built-in W/A/S/D flying, plus a dash on Left Shift.
-- Turn it on in assets/ships/player_ship.json:
--
--   "script": "scripts/lua/ships/player.lua",
--   "controller": "fly_with_dash",
--
-- A controller runs once per simulation step with a ShipContext: world, entity (the
-- ship), delta_time, fly_default() (the built-in handling) and forward() (the way the
-- nose points). If it fails, it is switched off until F5 and the built-in handling
-- flies the ship meanwhile.

local DASH_SPEED = 520     -- px/s added along the nose
local DASH_TIME = 0.25     -- seconds the dash ignores the ship's max speed
local DASH_COOLDOWN = 1.2  -- seconds from one dash to the next

-- per ship, so this keeps working if there is ever more than one
local dashing, cooldown, shift_was_down = {}, {}, {}

function fly_with_dash(context)
    local ship, dt = context.entity, context.delta_time
    dashing[ship] = math.max(0, (dashing[ship] or 0) - dt)
    cooldown[ship] = math.max(0, (cooldown[ship] or 0) - dt)

    -- a dash starts on the press, not while Shift is held
    local shift = sf.Keyboard.is_key_pressed(sf.Keyboard.Key.LShift)
    if shift and not shift_was_down[ship] and cooldown[ship] == 0 then
        local body = context.world.ecs:get_rigidbody(ship)
        body.velocity = body.velocity + context:forward() * DASH_SPEED
        dashing[ship], cooldown[ship] = DASH_TIME, DASH_COOLDOWN
        effects.trigger("dash", ship) -- give "dash" effects in actions.json or the ship's "effects"
    end
    shift_was_down[ship] = shift

    -- the built-in handling caps the speed, so it waits until the dash is over
    if dashing[ship] == 0 then context:fly_default() end
end

game.event_handler:on_entity_died(function(event)
    dashing[event.entity], cooldown[event.entity], shift_was_down[event.entity] = nil, nil, nil
end)
