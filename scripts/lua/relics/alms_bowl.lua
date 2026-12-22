-- Alms Bowl (assets/entities/relics/alms_bowl.json): scrap repairs the hull a little.

local SCRAP = 10
local REPAIR = 2

function give(context)
    local state = context.trait.state -- saved with the run
    state.scrap = (state.scrap or 0) + context.event.amount
    local times = state.scrap // SCRAP
    if times < 1 then return end
    state.scrap = state.scrap - times * SCRAP
    context.ecs:get_health(context.ship):heal(REPAIR * times * context.trait.strength)
end
