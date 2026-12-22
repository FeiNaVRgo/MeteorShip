-- What Fire's shapes do on the reactor board (assets/reactor/fire_*.json): enemies the ship kills
-- explode, the blasts set others on fire, and those that die burning explode as well.

local REACH = 110        -- px a blast reaches; further the stronger it is
local COMBUSTION = 10    -- damage of a kill's blast
local WILDFIRE = 6       -- damage a second of the fire a blast starts
local WILDFIRE_TIME = 3  -- seconds it burns
local FIRESTORM = 12     -- damage of a burning enemy's blast
local PICTURE = 28       -- px of its reach for each time the Explosion sprite is enlarged

-- a blast where the enemy died, as strong as the power it is from
local function blast(context, damage)
    local ecs, strength = context.ecs, context.trait.strength
    local at = ecs:get_transform(context.victim).position
    local reach = REACH * math.sqrt(strength)
    local wildfire = context:strength_of("shape:fire_square")
    for _, enemy in ipairs(ecs:entities_with_enemy()) do
        if enemy ~= context.victim and ecs:is_entity_alive(enemy) and (ecs:get_transform(enemy).position - at):length() <= reach then
            -- on fire first: one the blast kills dies burning
            if wildfire > 0 then ecs:burn(enemy, WILDFIRE * wildfire, WILDFIRE_TIME, context.ship) end
            ecs:damage(enemy, damage * strength, context.ship, DamageType.Explosion)
            if ecs:get_health(enemy).current <= 0 then ecs:state(enemy).died_in_blast = true end
        end
    end
    effects.sprite("Explosion", at.x, at.y, { scale = reach / PICTURE, glow = 0.3 })
    effects.flash(at.x, at.y, { color = { 255, 120, 40 }, radius = reach * 1.2, intensity = 0.9, duration = 0.3, fade = "linear" })
    effects.sound("explosion", 0.3)
end

-- the triangle: a kill explodes. What a blast kills doesn't, or one kill would clear the screen
function combustion(context)
    if not context.ecs:state(context.victim).died_in_blast then blast(context, COMBUSTION) end
end

-- the hexagon: whatever dies burning explodes, in a blast or not, so one sets off the next
function firestorm(context)
    if context.ecs:has_burning(context.victim) then blast(context, FIRESTORM) end
end
