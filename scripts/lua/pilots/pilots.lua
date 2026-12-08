-- The pilots on the pilot select screen, in this order (CUSTOM_ENTITIES.md, Pilots).
-- Every file in scripts/lua/pilots runs when the game starts, in name order; F5 runs
-- them again, and the next run (or the pilot select screen) sees the changes.
--
-- portrait names a sprite: the pilots' are 48x48 sheets in assets/sprites/Sheets/Pilots,
-- an open-eyed frame and a blink.
--
-- stats multiply the ship's (1 = no change): hull, speed, handling and pickup_range when
-- the ship is made; damage, fire_rate, mana_recharge and scrap_gain all run long
-- (ecs:get_pilot_stats(ship) changes them during a run).

------------------------------------------------------------------------------------------
-- Rook: an old hound; the standard ship and kit, and a burst of fire when it counts

local OVERDRIVE = 2 -- fire rate times this while Overdrive runs

pilots.define("rook", {
    name = "Rook",
    description = "Steady hands, standard kit. Overdrive doubles the fire rate for a few seconds.",
    portrait = "Pilot-Rook",
    ship = "player_ship",
    abilities = {
        {
            name = "Overdrive", key = "LShift", cooldown = 12, duration = 4,
            use = function(context)
                local stats = context.ecs:get_pilot_stats(context.entity)
                stats.fire_rate = stats.fire_rate * OVERDRIVE
            end,
            on_end = function(context)
                local stats = context.ecs:get_pilot_stats(context.entity)
                stats.fire_rate = stats.fire_rate / OVERDRIVE
            end,
        },
    },
})

------------------------------------------------------------------------------------------
-- Vex: a fox with a torn ear; fast and fragile; blinks forward, and every kill brings the next blink closer

local BLINK_DISTANCE = 170 -- px along the nose
local BLINK_GUARD = 0.35   -- seconds nothing can hurt the ship after a blink
local KILL_REFUND = 0.5    -- seconds off Blink's cooldown per kill

pilots.define("vex", {
    name = "Vex",
    description = "Fast, fragile, and never where you aimed. Kills bring the next Blink closer.",
    portrait = "Pilot-Vex",
    ship = "interceptor",
    locked = "Clear wave 5", -- scripts/lua/unlocks/unlocks.lua says when
    stats = { hull = 0.75, speed = 1.2, handling = 1.25, fire_rate = 1.1 },
    loadout = { turrets = { "repeater" }, spells = { "keen_edge", "ricochet_shard" } },
    abilities = {
        {
            name = "Blink", key = "LShift", cooldown = 2.5,
            use = function(context)
                local ship = context.entity
                local transform = context.ecs:get_transform(ship)
                transform.position = transform.position + context:forward() * BLINK_DISTANCE
                context.ecs:get_health(ship).invulnerable_for = BLINK_GUARD
                effects.trigger("dash", ship) -- give "dash" effects in actions.json
            end,
        },
    },
    on_kill = function(context)
        local abilities = context.ecs:get_abilities(context.ship)
        abilities:set_remaining("Blink", math.max(0, abilities:remaining("Blink") - KILL_REFUND))
    end,
})

------------------------------------------------------------------------------------------
-- Bastion: a scarred bear in plating; slow and heavy; no single hit takes much, and Bulwark takes none at all

local HIT_CAP = 20 -- the most one hit can take

pilots.define("bastion", {
    name = "Bastion",
    description = "Heavy plating: no single hit takes more than " .. HIT_CAP .. ". Bulwark shrugs off everything for a while.",
    portrait = "Pilot-Bastion",
    ship = "bulwark",
    locked = "Destroy 3 gunships",
    stats = { hull = 1.4, speed = 0.85, handling = 0.8, damage = 1.15, pickup_range = 1.2 },
    loadout = { turrets = { "scatter_cannon" }, spells = { "heavy_payload", "mend" } },
    abilities = {
        {
            name = "Bulwark", key = "LShift", cooldown = 14, duration = 3,
            use = function(context)
                context.ecs:get_health(context.entity).invulnerable_for = context.duration
            end,
        },
    },
    on_damage = function(context)
        return math.min(context.amount, HIT_CAP)
    end,
})
