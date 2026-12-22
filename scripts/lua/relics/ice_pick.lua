-- Ice Pick (assets/entities/relics/ice_pick.json): what is slowed takes more damage from the ship.

local MORE = 0.25

function chip(context)
    if not context.world.ecs:has_slowed(context.entity) then return end
    return context.amount * (1 + MORE * context.trait.strength)
end
