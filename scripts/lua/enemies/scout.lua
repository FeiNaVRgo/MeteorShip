function scout_has_target(context, parameters)
    if context.player_entity == nil then
        return false
    end

    local ecs = context.world.ecs
    if not ecs:is_entity_alive(context.player_entity)
        or not ecs:has_transform(context.entity)
        or not ecs:has_transform(context.player_entity) then
        return false
    end

    local position = ecs:get_transform(context.entity).position
    local target = ecs:get_transform(context.player_entity).position
    return (target - position):length() <= parameters.sight_range
end

function scout_chase(context, parameters)
    local ecs = context.world.ecs
    local position = ecs:get_transform(context.entity).position
    local target = ecs:get_transform(context.player_entity).position
    local direction = target - position
    if direction:length() > 0 then
        -- steer rather than set velocity, so knockback shows and then fades
        ecs:steer(context.entity, direction:normalized() * parameters.speed)
    else
        ecs:steer(context.entity, sf.Vector2f(0, 0))
    end
    return "SUCCESS"
end

-- each scout's current wander heading in radians, keyed by entity
local wander_heading = {}

function scout_patrol(context, parameters)
    local heading = wander_heading[context.entity] or (math.random() * 2 * math.pi)
    -- drift the heading a little each tick for a slow, meandering turn
    heading = heading + (math.random() - 0.5) * 2 * parameters.patrol_turn_rate * context.delta_time
    wander_heading[context.entity] = heading
    local speed = parameters.patrol_speed or 30
    context.world.ecs:steer(context.entity, sf.Vector2f(math.cos(heading) * speed, math.sin(heading) * speed))
    return "SUCCESS"
end

-- forget the heading of scouts that die, so the table doesn't grow forever
game.event_handler:on_entity_died(function(event)
    wander_heading[event.entity] = nil
end)
