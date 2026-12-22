-- Ash Lung (assets/entities/relics/ash_lung.json): an enemy the ship kills scorches those near it (at once: it doesn't set them on fire).

local REACH = 130 -- px
local DAMAGE = 6

function burn_near(context)
    local ecs = context.ecs
    local at = ecs:get_transform(context.victim).position
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if enemy ~= context.victim and ecs:is_entity_alive(enemy) and (ecs:get_transform(enemy).position - at):length() <= REACH then
            ecs:damage(enemy, DAMAGE * context.trait.strength, context.ship, DamageType.Fire)
        end
    end
    effects.flash(at.x, at.y, { color = { 255, 130, 50 }, radius = REACH, intensity = 0.9, duration = 0.25, fade = "linear" })
end
