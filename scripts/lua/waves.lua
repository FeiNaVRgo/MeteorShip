-- Spawn functions for assets/waves/default.json ("script": "scripts/lua/waves.lua").
-- Each gets the entry's context (enemy, index, count, side, center, view_size, ship,
-- world) and returns where to put that enemy.

-- just past the edge of the view in direction (dx, dy) from the middle, plus `extra` px
local function off_screen(context, direction, extra)
    local half = context.view_size * 0.5
    local d = direction * (1 / math.max(direction:length(), 0.0001))
    local tx = d.x ~= 0 and half.x / math.abs(d.x) or math.huge
    local ty = d.y ~= 0 and half.y / math.abs(d.y) or math.huge
    return context.center + d * (math.min(tx, ty) + (extra or 80))
end

-- half from the left, half from the right, stacked up and down
function pincer(context)
    local side = (context.index % 2 == 0) and -1 or 1
    local row = math.floor((context.index - 1) / 2)
    local spread = (row - (math.ceil(context.count / 2) - 1) / 2) * 70
    return off_screen(context, sf.Vector2f(side, 0), 60) + sf.Vector2f(0, spread)
end

-- a ring all the way round the ship, closing in from beyond the view
function circle_ship(context)
    local angle = (context.index - 1) / context.count * 2 * math.pi
    local around = context.ship or context.center
    local reach = context.view_size:length() * 0.5 + 60
    return around + sf.Vector2f(math.cos(angle), math.sin(angle)) * reach
end

-- from behind the ship, wherever it is heading
function behind(context)
    local ecs = context.world.ecs
    local ship = ecs:entities_with_player()[1]
    local back = sf.Vector2f(0, 1)
    if ship and ecs:has_transform(ship) then
        local r = ecs:get_transform(ship).rotation:as_radians()
        back = sf.Vector2f(-math.sin(r), math.cos(r)) -- the nose is at -y, so "behind" is +y turned with it
    end
    local spread = (context.index - (context.count + 1) / 2) * 60
    local across = sf.Vector2f(-back.y, back.x)
    return off_screen(context, back, 80) + across * spread
end

-- the boss: straight ahead of the ship, well off screen, so it is seen coming
function boss_entry(context)
    local ecs = context.world.ecs
    local ship = ecs:entities_with_player()[1]
    local ahead = sf.Vector2f(0, -1)
    if ship and ecs:has_transform(ship) then
        local r = ecs:get_transform(ship).rotation:as_radians()
        ahead = sf.Vector2f(math.sin(r), -math.cos(r))
    end
    return off_screen(context, ahead, 260)
end
