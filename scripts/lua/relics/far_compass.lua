-- Far Compass (assets/entities/relics/far_compass.json): more damage far out from where the run
-- started.

local MOST = 0.25
local FAR = 16 -- chunks from the start where it gives all of it

function far_out(context)
    local world = context.world
    local out = world.chunks:distance_at(world.ecs:get_transform(context.source).position)
    return context.amount * (1 + MOST * math.min(1, out / FAR) * context.trait.strength)
end
