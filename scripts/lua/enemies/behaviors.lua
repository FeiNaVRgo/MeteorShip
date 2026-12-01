-- Ready-made enemy hooks. Name them in an enemy's JSON, for example:
--
--   "script": "scripts/lua/enemies/behaviors.lua",
--   "behavior": { "on_spawn": "vary_health", "on_death": "split_on_death" }
--
-- Each hook gets an EnemyContext: world, entity (the enemy), killer (on_death, nil when
-- unknown) and ship (on_contact). A hook that fails is switched off until F5.

-- on_spawn: every enemy a little different, with 80% to 120% of its health
function vary_health(context)
    local health = context.world.ecs:get_health(context.entity)
    health.max = health.max * (0.8 + math.random() * 0.4)
    health.current = health.max
end

-- on_contact: a kamikaze. It rams the ship for 25 damage and blows itself up, dying the
-- normal way (score, drops, its "death" effects). Give the enemy "contact_damage": 0 so
-- the usual contact damage doesn't come on top.
function explode_on_contact(context)
    local ecs = context.world.ecs
    ecs:damage(context.ship, 25, context.entity)
    ecs:damage(context.entity, ecs:get_health(context.entity).max)
end

-- on_death: splits into two enemies of SPLIT_INTO. The halves don't split again, even
-- when SPLIT_INTO is the enemy itself.
local SPLIT_INTO = "scout"

function split_on_death(context)
    local ecs = context.world.ecs
    if ecs:state(context.entity).is_half then return end
    local position = ecs:get_transform(context.entity).position
    for side = -1, 1, 2 do
        local half = context.world:spawn_enemy(SPLIT_INTO, position + sf.Vector2f(side * 24, 0))
        if half then ecs:state(half).is_half = true end
    end
end

-- An enemy with a script of its own can borrow these:
--   explode_on_contact = require("enemies.behaviors").explode_on_contact
return { vary_health = vary_health, explode_on_contact = explode_on_contact, split_on_death = split_on_death }
