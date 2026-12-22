-- Kite Key (assets/entities/relics/kite_key.json): the faster the ship flies, the more damage it does.

local MOST = 0.2 -- at its top speed

function charge(context)
    local ecs, ship = context.world.ecs, context.source
    local top = ecs:get_player(ship).max_speed
    local share = top > 0 and math.min(1, ecs:get_rigidbody(ship).velocity:length() / top) or 0
    return context.amount * (1 + MOST * share * context.trait.strength)
end
