-- Kindling Jar (assets/entities/relics/kindling_jar.json): every 5th shot that hits lights a fire.

local EVERY = 5   -- hits for each fire
local BURN = 4    -- damage a second
local SECONDS = 3

function count_hit(context)
    local event = context.event
    -- only the ship's shots: not its fires, its blasts or its ramming
    if event.source ~= context.ship or not event.projectile or event.entity == context.ship then return end
    local state = context.trait.state -- saved with the run
    state.hits = (state.hits or 0) + 1
    if state.hits < EVERY then return end
    state.hits = 0
    context.ecs:burn(event.entity, BURN * context.trait.strength, SECONDS, context.ship)
end
