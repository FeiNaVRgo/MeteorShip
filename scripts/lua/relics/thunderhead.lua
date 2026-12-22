-- Thunderhead (assets/entities/relics/thunderhead.json): every 15th kill, lightning strikes every
-- enemy on screen. Those it kills count towards the next.

local lightning = require("common.lightning")

local EVERY = 15  -- kills
local DAMAGE = 15

function count_kill(context)
    local state, ecs = context.trait.state, context.ecs
    state.kills = (state.kills or 0) + 1
    if state.kills < EVERY then return end
    state.kills = 0
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:is_entity_alive(enemy) and ecs:get_health(enemy).current > 0 and context.world:is_on_screen(ecs:get_transform(enemy).position) then
            lightning.from_above(context, enemy, DAMAGE * context.trait.strength)
        end
    end
    effects.sound("explosion", 0.4)
end
