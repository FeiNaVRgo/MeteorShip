-- Permafrost Heart (assets/entities/relics/permafrost_heart.json): low hull freezes those near, once
-- a wave. (on_low_health is a hit that takes something from above 30% of its health to below.)

local REACH = 380 -- px
local SECONDS = 2.5

function freeze_near(context)
    local state = context.trait.state -- saved with the run
    if context.event.entity ~= context.ship or state.spent then return end
    state.spent = true
    local ecs = context.ecs
    local at = ecs:get_transform(context.ship).position
    local function freeze(list, keep)
        for _, entity in ipairs(list) do
            if ecs:is_entity_alive(entity) and not (keep and keep(entity)) and (ecs:get_transform(entity).position - at):length() <= REACH then
                ecs:slow(entity, 1, SECONDS * context.trait.strength)
            end
        end
    end
    freeze(ecs:entities_with_enemy())
    freeze(ecs:entities_with_projectile(), function(shot) return ecs:get_projectile(shot).owner == context.ship end)
    effects.trigger("deep_freeze", context.ship)
end

function thaw(context) context.trait.state.spent = false end
