-- Morning Bell (assets/entities/relics/morning_bell.json): some hull back at the start of every wave.

local REPAIR = 8

function ring(context)
    context.ecs:get_health(context.ship):heal(REPAIR * context.trait.strength)
    local at = context.ecs:get_transform(context.ship).position
    effects.flash(at.x, at.y, { color = { 255, 236, 180 }, radius = 150, intensity = 1.1, duration = 0.5, fade = "linear" })
end
