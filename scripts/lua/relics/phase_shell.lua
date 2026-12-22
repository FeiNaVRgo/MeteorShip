-- Phase Shell (assets/entities/relics/phase_shell.json): nothing hurts the ship for a moment.

function slip_out(context)
    context.duration = context.duration * context.trait.strength
    local health = context.ecs:get_health(context.entity)
    -- never less than it has already (a hit just taken, a pilot's own ability)
    health.invulnerable_for = math.max(health.invulnerable_for, context.duration)

    effects.trigger("phase_shell", context.entity) -- blinks for as long as it lasts (actions.json)
end
