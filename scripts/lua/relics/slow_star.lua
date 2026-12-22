-- Slow Star (assets/entities/relics/slow_star.json): an ability slows every enemy on screen, whoever's
-- ability it is.

local SLOW = 0.5
local SECONDS = 3

function slow_down(context)
    if context.event.entity ~= context.ship then return end
    local ecs, any = context.ecs, false
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:is_entity_alive(enemy) and context.world:is_on_screen(ecs:get_transform(enemy).position) then
            any = ecs:slow(enemy, SLOW, SECONDS * context.trait.strength) or any
        end
    end
    if any then effects.trigger("slow_star", context.ship) end
end
