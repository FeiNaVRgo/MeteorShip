-- What Storm's shapes do on the reactor board (assets/reactor/storm_*.json): the ship's hits jump on
-- to other enemies now and then, further with the square, and lightning strikes by itself.

local lightning = require("common.lightning")

local ARC_EVERY = 8        -- hits
local ARC_JUMPS = 2
local ARC = 8              -- damage
local CHAIN_JUMPS = 5      -- with the square
local CHAIN = 4            -- damage it adds
local THUNDER_EVERY = 2    -- s
local THUNDER = 24         -- damage

-- the triangle, and what the square makes of it
function arc(context)
    local event = context.event
    -- only the ship's shots: not its fires, its blasts, its ramming or this very lightning
    if event.source ~= context.ship or not event.projectile or event.entity == context.ship then return end
    local state = context.trait.state -- saved with the run
    state.hits = (state.hits or 0) + 1
    if state.hits < ARC_EVERY then return end
    state.hits = 0
    local chain = context:strength_of("shape:storm_square")
    lightning.jump(context, event.entity, chain > 0 and CHAIN_JUMPS or ARC_JUMPS, ARC * context.trait.strength + CHAIN * chain)
end

-- the hexagon: one of those on screen, whoever it is; it waits for someone to strike
function thunderstorm(context)
    local state, ecs = context.trait.state, context.ecs
    state.wait = math.max(0, (state.wait or THUNDER_EVERY) - context.delta_time)
    if state.wait > 0 then return end
    local seen = {}
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:is_entity_alive(enemy) and ecs:get_health(enemy).current > 0 and context.world:is_on_screen(ecs:get_transform(enemy).position) then
            seen[#seen + 1] = enemy
        end
    end
    if #seen == 0 then return end
    state.wait = THUNDER_EVERY
    lightning.from_above(context, seen[math.random(#seen)], THUNDER * context.trait.strength)
end
