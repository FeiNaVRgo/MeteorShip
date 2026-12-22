-- Salvage Heart (assets/entities/relics/salvage_heart.json): every 10th kill repairs the hull.

local EVERY = 10 -- kills for each repair
local REPAIR = 5 -- hull

function count_kill(context)
    local state = context.trait.state -- saved with the run
    state.kills = (state.kills or 0) + 1
    if state.kills < EVERY then return end
    state.kills = 0

    context.ecs:get_health(context.ship):heal(REPAIR * context.trait.strength)
    local at = context.ecs:get_transform(context.ship).position
    effects.flash(at.x, at.y, { color = { 120, 255, 150 }, radius = 100, intensity = 1.2, duration = 0.35, fade = "linear" })
    effects.sound("pickup", 0.4)
end
