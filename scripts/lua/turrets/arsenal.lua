-- Hooks for the turrets in assets/entities/turrets. Every turret file that names a
-- function here has "script": "scripts/lua/turrets/arsenal.lua".

-- target: the enemy on screen with the least health left (borrowed from targeting.lua)
target_weakest = require("turrets.targeting").target_weakest

-- spread_function (sweeper): shots sweep from one side of the spread to the other and back
function sweep(context)
    local phase = (context.shot_number % 10) / 9           -- 0 .. 1 over 10 shots
    local swing = math.abs(phase * 2 - 1) * 2 - 1           -- -1 .. 1 .. -1
    return context.aim_angle + math.rad(context.spread) * swing
end

-- spread_function (dreadnought battery): each burst turns a little further, so the
-- bursts wind into a spiral
function spiral(context)
    return context.aim_angle + context.shot_number * 0.035
end
