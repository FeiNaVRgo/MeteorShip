-- Lightning, for whatever makes it (Storm's shapes and relics): require("common.lightning"). Each
-- takes a hook's context, whose ship is credited with the damage. It is DamageType.Electric.

local lightning = {}

lightning.REACH = 260 -- px it jumps

local function position(ecs, entity) return ecs:get_transform(entity).position end

-- damages the enemy, with a bolt to it from that point
function lightning.strike(context, enemy, from, damage)
    local ecs = context.ecs
    local at = position(ecs, enemy)
    effects.bolt(from.x, from.y, at.x, at.y)
    ecs:damage(enemy, damage, context.ship, DamageType.Electric)
end

-- one out of nowhere, from above the enemy
function lightning.from_above(context, enemy, damage)
    lightning.strike(context, enemy, position(context.ecs, enemy) + sf.Vector2f(math.random(-60, 60), -420), damage)
end

-- jumps from that enemy to the one nearest to it, from there to the next... `times` times, to
-- each only once. Returns how many it reached.
function lightning.jump(context, enemy, times, damage)
    local ecs = context.ecs
    if not ecs:has_transform(enemy) then return 0 end
    local at, been, left = position(ecs, enemy), { [enemy] = true }, {}
    for _, other in ipairs(ecs:entities_with_enemy()) do
        if other ~= enemy and ecs:is_entity_alive(other) and ecs:get_health(other).current > 0 then left[#left + 1] = other end
    end
    for reached = 0, times - 1 do
        local best, distance
        for _, other in ipairs(left) do
            local far = not been[other] and (position(ecs, other) - at):length()
            if far and far <= lightning.REACH and (not best or far < distance) then best, distance = other, far end
        end
        if not best then return reached end
        been[best] = true
        local there = position(ecs, best)
        lightning.strike(context, best, at, damage)
        at = there
    end
    return times
end

return lightning
