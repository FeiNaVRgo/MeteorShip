-- Behavior-tree actions for enemies that keep their distance instead of charging.
-- Used by BTreeXML/orbit_enemy.xml; parameters come from the enemy's JSON "parameters".

-- Circle the ship at `orbit_radius` px (default 320), at `speed` px/s along the circle.
-- Each enemy picks a direction (clockwise or not) the first time and keeps it, so a
-- group spreads around the ship. Steers, so knockback still shows.
function orbit_player(context, parameters)
    local ecs = context.world.ecs
    local self, ship = context.entity, context.player_entity
    if ship == nil or not ecs:is_entity_alive(ship) or not ecs:has_transform(ship) then return "FAILURE" end
    local state = ecs:state(self)
    if state.orbit_direction == nil then state.orbit_direction = (math.random() < 0.5) and -1 or 1 end

    local position = ecs:get_transform(self).position
    local offset = position - ecs:get_transform(ship).position
    local distance = offset:length()
    if distance < 1 then offset, distance = sf.Vector2f(1, 0), 1 end
    local outward = offset * (1 / distance)
    local along = sf.Vector2f(-outward.y, outward.x) * state.orbit_direction

    local radius = parameters.orbit_radius or 320
    local speed = parameters.speed or 80
    -- in or out towards the circle, at most as fast as it goes round
    local correction = math.max(-1, math.min(1, (radius - distance) / 120))
    local velocity = along * speed + outward * (correction * speed * 1.5)
    ecs:steer(self, velocity)
    return "SUCCESS"
end

-- Pickets (BTreeXML/picket_enemy.xml) guard what a chunk generator left lying in space.
-- A picket's post is where it was made, kept in its state.
local function picket_post(ecs, entity)
    local state = ecs:state(entity)
    if state.picket_post == nil then
        state.picket_post = ecs:get_transform(entity).position
    end
    return state.picket_post
end

-- The ship is within `sight_range` px, and the picket is still within `leash` px of its
-- post (further out it gives up and goes back).
function picket_has_target(context, parameters)
    local ecs = context.world.ecs
    local ship = context.player_entity
    if ship == nil or not ecs:is_entity_alive(ship) or not ecs:has_transform(ship)
        or not ecs:has_transform(context.entity) then
        return false
    end
    local position = ecs:get_transform(context.entity).position
    if (position - picket_post(ecs, context.entity)):length() > parameters.leash then
        return false
    end
    return (ecs:get_transform(ship).position - position):length() <= parameters.sight_range
end

-- Back to the post at `speed` px/s, slowing on the way in, and hold within `hold_radius` px.
function picket_hold(context, parameters)
    local ecs = context.world.ecs
    local to_post = picket_post(ecs, context.entity) - ecs:get_transform(context.entity).position
    local distance = to_post:length()
    if distance <= parameters.hold_radius then
        ecs:steer(context.entity, sf.Vector2f(0, 0))
    else
        ecs:steer(context.entity, to_post:normalized() * math.min(parameters.speed, distance))
    end
    return "SUCCESS"
end
