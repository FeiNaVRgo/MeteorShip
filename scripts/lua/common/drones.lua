-- Drones that fly with the ship, for whatever has one: require("common.drones"). Something that has a
-- drone keeps it in its on_update, every step; when it no longer does, the drone leaves. What the
-- drone does is up to it.

local drones = {}

-- the ship's drone of that name, with that sprite; nil when there is no ship to fly with
function drones.keep(context, name, sprite) return context.world:keep_drone(context.ship, name, sprite) end

-- turns its nose towards a point
function drones.look(ecs, drone, point)
    local transform = ecs:get_transform(drone)
    local way = point - transform.position
    if way:length() > 0 then transform.rotation = sf.radians(math.atan(way.x, -way.y)) end -- its nose is up in its picture
end

return drones
