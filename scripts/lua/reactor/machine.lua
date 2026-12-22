-- What Machine's shapes do on the reactor board (assets/reactor/machine_*.json): more scrap (the
-- triangle's file says that by itself), and drones that fly with the ship and shoot by themselves.
-- Their shots are the ship's, so what its relics and shapes make of a hit they make of a drone's too.

local drones = require("common.drones")

local EVERY = 0.6  -- s between a drone's shots
local REACH = 400  -- px it shoots
local DAMAGE = 4   -- as the shot's file says, drone_bolt.json

-- one drone, which keeps its own time in the trait's state
local function fight(context, name)
    local drone = drones.keep(context, name, "Drone-Guard")
    local state = context.trait.state -- saved with the run
    state[name] = math.max(0, (state[name] or EVERY) - context.delta_time)
    if not drone or state[name] > 0 then return end
    local ecs = context.ecs
    local at = ecs:get_transform(drone).position
    local enemy = context.world:nearest_enemy(at)
    if not enemy then return end
    local there = ecs:get_transform(enemy).position
    if (there - at):length() > REACH then return end
    state[name] = EVERY
    drones.look(ecs, drone, there)
    local shot = context.world:cast("drone_bolt", context.ship, at, there)
    if shot then ecs:get_damage_amount(shot).amount = DAMAGE * context.trait.strength end
end

-- the square
function guard(context) fight(context, "guard 1") end

-- the hexagon
function swarm(context)
    fight(context, "guard 2")
    fight(context, "guard 3")
end
