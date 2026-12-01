-- Ready-made turret target functions. Name one in a turret's JSON:
--
--   "script": "scripts/lua/turrets/targeting.lua",
--   "target": "target_weakest",
--
-- In automatic mode the turret aims at what the function returns: an enemy (an entity),
-- a point (sf.Vector2f), or nil to hold fire. It gets a TargetContext: world, owner (the
-- ship) and origin (where the turret sits). Manual turrets aim at the mouse as always.
-- If the function fails it is switched off until F5, and the turret aims at the nearest
-- enemy meanwhile.

-- the enemy on screen with the least health left, to finish things off
function target_weakest(context)
    local world = context.world
    local ecs = world.ecs
    local best, lowest = nil, math.huge
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if ecs:has_health(enemy) and ecs:has_transform(enemy)
            and world:is_on_screen(ecs:get_transform(enemy).position) then
            local health = ecs:get_health(enemy).current
            if health < lowest then best, lowest = enemy, health end
        end
    end
    return best
end

-- the nearest enemy, aimed where it will be when the shot gets there
local SHOT_SPEED = 500 -- px/s; the speed of the turret's bolts (pulse_bolt flies at 500)

function target_leading(context)
    local world = context.world
    local ecs = world.ecs
    local enemy = world:nearest_enemy(context.origin)
    if enemy == nil then return nil end
    local position = ecs:get_transform(enemy).position
    if not ecs:has_rigidbody(enemy) then return position end
    local time = (position - context.origin):length() / SHOT_SPEED
    return position + ecs:get_rigidbody(enemy).velocity * time
end

-- A turret with a script of its own can borrow these:
--   target_weakest = require("turrets.targeting").target_weakest
return { target_weakest = target_weakest, target_leading = target_leading }
