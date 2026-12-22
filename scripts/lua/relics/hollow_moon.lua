-- Hollow Moon (assets/entities/relics/hollow_moon.json): some of the hits on the ship do nothing.

local CHANCE = 0.15

function pass_through(context)
    -- a black hole goes through everything
    if context.damage_type == DamageType.Gravity or math.random() >= CHANCE * context.trait.strength then return end
    effects.trigger("pass_through", context.entity)
    return 0
end
