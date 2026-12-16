-- An example ship controller: the built-in flying, plus a dash on the player's ABILITY 1
-- control (Left Shift unless they changed it in Settings -> KEYBINDS).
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

function fly_with_dash(context)
    local ship, dt = context.entity, context.delta_time
    -- the dash timers live in the ship's own state
    local state = context.world.ecs:state(ship)
    state.dashing = math.max(0, (state.dashing or 0) - dt)
    state.dash_cooldown = math.max(0, (state.dash_cooldown or 0) - dt)

    -- a dash starts on the press, not while the key is held
    local shift = controls.is_down("ability_1")
    if shift and not state.shift_was_down and state.dash_cooldown == 0 then
        local body = context.world.ecs:get_rigidbody(ship)
        body.velocity = body.velocity + context:forward() * DASH_SPEED
        state.dashing, state.dash_cooldown = DASH_TIME, DASH_COOLDOWN
        effects.trigger("dash", ship) -- give "dash" effects in actions.json or the ship's "effects"
    end
    state.shift_was_down = shift

    -- the built-in handling caps the speed, so it waits until the dash is over
    if state.dashing == 0 then context:fly_default() end
end
