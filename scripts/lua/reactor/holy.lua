-- What Holy's shapes do on the reactor board (assets/reactor/holy_*.json): a shield that blocks a
-- hit now and then, repairs from what it blocks, and once a wave a deadly hit that isn't.
--
-- A black hole goes through all of it, as through everything (DamageType.Gravity).

local AEGIS_BACK = 20 -- s until the shield is back; less the stronger it is
local GRACE = 8       -- hull
local LAST_LIGHT = 2  -- s

local GOLD = sf.Color(255, 226, 140)

-- the triangle: the shield charges before it is there, the first time too
function aegis(context)
    local state = context.trait.state -- saved with the run
    if not state.up then
        state.wait = (state.wait or AEGIS_BACK) - context.delta_time * context.trait.strength
        if state.wait > 0 then return end
        state.up, state.wait = true, nil
        effects.trigger("shield_up", context.ship)
    end
    local bubble = context.ecs:add_bubble(context.ship) -- to see it, for as long as this keeps on
    bubble.color, bubble.time_left = GOLD, 0.2
end

function aegis_hit(context)
    local state = context.trait.state
    if not state.up or context.damage_type == DamageType.Gravity then return end
    state.up = false
    local ecs, ship = context.world.ecs, context.entity
    ecs:remove_bubble(ship)
    local health = ecs:get_health(ship)
    -- safe for a moment, as after any other hit
    health.invulnerable_for = math.max(health.invulnerable_for, health.invulnerability_time)
    effects.trigger("shield_break", ship)
    -- the square: what is blocked repairs
    local grace = context:strength_of("shape:holy_square")
    if grace > 0 then health:heal(GRACE * grace) end
    return 0
end

-- the hexagon
function last_light(context)
    local state = context.trait.state
    if state.spent or context.amount < context.health or context.damage_type == DamageType.Gravity then return end
    state.spent, state.safe = true, true
    effects.trigger("last_light", context.entity)
    return math.max(0, context.health - 1)
end

-- (after the hit, which leaves it as safe as any other hit does)
function last_light_safe(context)
    local state = context.trait.state
    if not state.safe then return end
    state.safe = nil
    local health = context.ecs:get_health(context.ship)
    health.invulnerable_for = math.max(health.invulnerable_for, LAST_LIGHT * context.trait.strength)
    effects.trigger("still_safe", context.ship) -- blinks for as long
end

function last_light_again(context) context.trait.state.spent = nil end
