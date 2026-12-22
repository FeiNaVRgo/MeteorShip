-- Spite Coil (assets/entities/relics/spite_coil.json): whoever hits the ship takes half of it back.

local lightning = require("common.lightning")

local SHARE = 0.5

-- on_damage: before a hit lands on the ship; it returns nothing, so the hit stays as it is
function hit_back(context)
    local ecs, enemy = context.world.ecs, context.source
    if not enemy or enemy == context.entity or not ecs:is_entity_alive(enemy) or not ecs:has_transform(enemy) then return end
    lightning.strike({ ecs = ecs, ship = context.entity }, enemy, ecs:get_transform(context.entity).position,
        context.amount * SHARE * context.trait.strength)
end
