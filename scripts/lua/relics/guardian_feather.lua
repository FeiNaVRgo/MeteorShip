-- Guardian Feather (assets/entities/relics/guardian_feather.json): the ship is safe for longer after a
-- hit.

local LONGER = 0.5 -- s

function shelter(context)
    if context.event.entity ~= context.ship then return end
    local health = context.ecs:get_health(context.ship)
    if health.dead then return end
    health.invulnerable_for = health.invulnerable_for + LONGER * context.trait.strength
    effects.trigger("still_safe", context.ship) -- blinks for as long
end
