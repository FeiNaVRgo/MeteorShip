-- Brine Nozzle (assets/entities/relics/brine_nozzle.json): the ship's shots slow what they hit.

local SLOW = 0.2
local SECONDS = 2

function slow_down(context)
    local event = context.event
    -- only the ship's shots: not its fires, its blasts or its ramming
    if event.source ~= context.ship or not event.projectile or event.entity == context.ship then return end
    context.ecs:slow(event.entity, SLOW * context.trait.strength, SECONDS)
end
