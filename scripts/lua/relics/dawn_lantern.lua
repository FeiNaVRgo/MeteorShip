-- Dawn Lantern (assets/entities/relics/dawn_lantern.json): whatever repairs the hull, light hits the
-- enemies near it. It watches the hull, so everything that repairs it counts, and only what it
-- really gains.

local TIMES = 3
local REACH = 280 -- px
local LEAST = 2   -- hull; less waits for more

function watch(context)
    local state, ecs = context.trait.state, context.ecs
    local health = ecs:get_health(context.ship)
    local gained = health.current - (state.hull or health.current)
    -- (a hull that got bigger isn't one that was repaired)
    if gained > 0 and health.max == state.most then state.light = (state.light or 0) + gained end
    state.hull, state.most = health.current, health.max
    if not state.light or state.light < LEAST then return end

    local damage = state.light * TIMES * context.trait.strength
    state.light = nil
    local at = ecs:get_transform(context.ship).position
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:is_entity_alive(enemy) and (ecs:get_transform(enemy).position - at):length() <= REACH then
            ecs:damage(enemy, damage, context.ship, DamageType.Holy)
        end
    end
    effects.trigger("dawn", context.ship)
end
