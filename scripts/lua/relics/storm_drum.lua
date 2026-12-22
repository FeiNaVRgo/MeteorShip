-- Storm Drum (assets/entities/relics/storm_drum.json): faster fire at the start of every wave.

local FASTER = 1.4
local SECONDS = 10

-- The pilot's fire rate and the time left are both saved with the run, so one that is carried on
-- in the middle of it ends as it should.
function roll(context)
    local state = context.trait.state
    if not state.left then
        local stats = context.ecs:get_pilot_stats(context.ship)
        stats.fire_rate = stats.fire_rate * FASTER
    end
    state.left = SECONDS * context.trait.strength
    local at = context.ecs:get_transform(context.ship).position
    effects.flash(at.x, at.y, { color = { 255, 216, 74 }, radius = 200, intensity = 1.2, duration = 0.5, fade = "linear" })
end

function fade(context)
    local state = context.trait.state
    if not state.left then return end
    state.left = state.left - context.delta_time
    if state.left > 0 then return end
    state.left = nil
    local stats = context.ecs:get_pilot_stats(context.ship)
    stats.fire_rate = stats.fire_rate / FASTER
end
