-- Behavior-tree actions for enemies that aim and fire their own turrets. Use them from
-- an enemy whose JSON sets "auto_fire": false, so the engine doesn't fire for it too:
--
--   <LuaAction script="scripts/lua/enemies/weapons.lua" function="fire_at_player"
--              parameters="json:{&quot;lead_speed&quot;:500}"
--              bt_parameters="{bt_parameters}" bt_context="{bt_context}"/>
--
-- Parameters come from the enemy's "parameters" in its JSON, overridden by the node's own:
--   fire_range      px; only fires when the player is this close (default: the enemy's "fire_range")
--   lead_speed      px/s, the speed of its shots; set it to aim where the player is going
--                   rather than where it is (leave it out to aim straight at the player)
--   on_screen_only  false lets it fire from off screen (default true, as auto fire does)
--
-- fire_at_player returns "SUCCESS" when it fired at least one turret and "FAILURE"
-- otherwise (no player, out of range, off screen, or nothing ready). Put it where a
-- failure doesn't stop the rest of the tree: last in a Sequence, inside ForceSuccess,
-- or in a Parallel.

-- where to aim to hit something at `target` moving at `velocity` with a shot of
-- `speed` fired from `from`; one prediction step, close enough for game targets
local function lead_point(from, target, velocity, speed)
    local time = (target - from):length() / speed
    return target + velocity * time
end

-- the angle (radians) from one point to another
local function angle_to(from, to)
    local direction = to - from
    return math.atan(direction.y, direction.x)
end

function fire_at_player(context, parameters)
    local ecs = context.world.ecs
    local self, player = context.entity, context.player_entity
    if player == nil or not ecs:is_entity_alive(player) or not ecs:has_enemy_weapons(self)
        or not ecs:has_transform(player) then
        return "FAILURE"
    end

    local weapons = ecs:get_enemy_weapons(self)
    local position = ecs:get_transform(self).position
    local target = ecs:get_transform(player).position

    local range = parameters.fire_range or weapons.range
    if (target - position):length() > range then return "FAILURE" end
    if parameters.on_screen_only ~= false and not context.world:is_on_screen(position) then return "FAILURE" end

    if parameters.lead_speed and parameters.lead_speed > 0 and ecs:has_rigidbody(player) then
        target = lead_point(position, target, ecs:get_rigidbody(player).velocity, parameters.lead_speed)
    end
    if weapons:fire_all(angle_to(position, target)) > 0 then return "SUCCESS" end
    return "FAILURE"
end
