-- Unbroken Seal (assets/entities/relics/unbroken_seal.json): more damage with a hull that is whole.

local MORE = 0.2
local WHOLE = 0.9 -- of its hull

function whole(context)
    local health = context.world.ecs:get_health(context.source)
    if health.current >= health.max * WHOLE then return context.amount * (1 + MORE * context.trait.strength) end
end
