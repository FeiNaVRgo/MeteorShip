-- Scorched Mirror (assets/entities/relics/scorched_mirror.json): a hit on the ship sets those near
-- it on fire.

local REACH = 280 -- px
local BURN = 8    -- damage a second
local SECONDS = 3

function burn_back(context)
    if context.event.entity ~= context.ship then return end
    local ecs = context.ecs
    local at = ecs:get_transform(context.ship).position
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:is_entity_alive(enemy) and (ecs:get_transform(enemy).position - at):length() <= REACH then
            ecs:burn(enemy, BURN * context.trait.strength, SECONDS, context.ship)
        end
    end
    effects.flash(at.x, at.y, { color = { 255, 130, 50 }, radius = REACH, intensity = 1.2, duration = 0.4, fade = "linear" })
end
