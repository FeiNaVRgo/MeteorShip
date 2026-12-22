-- Mender (assets/entities/relics/mender.json): a drone that repairs the hull, while there is an enemy on
-- screen (or waiting in the shop would repair it for nothing).

local drones = require("common.drones")

local EVERY = 2  -- s
local REPAIR = 1 -- hull

function mend(context)
    local ecs, state = context.ecs, context.trait.state
    local drone = drones.keep(context, "mender", "Drone-Mender")
    local at = ecs:get_transform(context.ship).position
    if drone then drones.look(ecs, drone, at) end
    state.wait = math.max(0, (state.wait or EVERY) - context.delta_time)
    if state.wait > 0 then return end
    local health = ecs:get_health(context.ship)
    if health.current >= health.max or not context.world:nearest_enemy(at) then return end
    state.wait = EVERY
    health:heal(REPAIR * context.trait.strength)
    if drone then
        local from = ecs:get_transform(drone).position
        effects.bolt(from.x, from.y, at.x, at.y, { color = sf.Color(110, 255, 150), width = 3, duration = 0.15 })
    end
end
