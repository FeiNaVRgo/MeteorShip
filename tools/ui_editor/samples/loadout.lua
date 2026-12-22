-- TAB: every slot, as the run scene writes them every frame (UI_SCREENS.md, A run's views),
-- over the HUD.
local function spell(turret, index, kind, picture, uses)
    local full = kind ~= nil
    return {
        collection = "turret", turret = turret, index = index,
        full = full, kind = kind or "empty", picture = full and picture or false,
        uses = uses and tostring(uses) or false, used_up = uses == 0,
    }
end

local function bag(index, kind, picture)
    local full = kind ~= nil
    return { collection = "backpack", index = index, full = full, kind = kind or "empty", picture = full and picture or false,
             uses = false, used_up = false }
end

return {
    beneath = { "hud" },
    model = {
        mounts = {
            {
                collection = "mount", index = 1, full = true, empty = false, kind = "turret", picture = "Pinpoint-icon",
                name = "Repeater", count = "3/5", manual = false, aim = "A", mana_text = "18/24", mana = 0.75,
                recharging = false, recharge = 0,
                slots = {
                    spell(1, 1, "projectile", "Fire-projectile"),
                    spell(1, 2, "modifier", "Pinpoint-speck"),
                    spell(1, 3, "projectile", "Missile-projectile", 2),
                    spell(1, 4),
                    spell(1, 5),
                },
            },
            {
                collection = "mount", index = 2, full = true, empty = false, kind = "turret", picture = "Flame-projectile",
                name = "Cannon", count = "1/3", manual = true, aim = "M", mana_text = "4/30", mana = 0.13,
                recharging = true, recharge = 0.4,
                slots = { spell(2, 1, "trigger", "Explosion", 0), spell(2, 2), spell(2, 3) },
            },
            { collection = "mount", index = 3, full = false, empty = true, kind = "empty", picture = false, slots = {} },
        },
        backpack = {
            bag(1, "multicast", "Frost-projectile"), bag(2, "utility", "Pinpoint-blast"), bag(3, "projectile", "Impact"),
            bag(4), bag(5), bag(6), bag(7), bag(8),
        },
        carried = 3,
        -- a kind of item without slots, when there is one: { title = "RELICS", slots = { { collection = "relics", index = 1, full = true, kind = ..., picture = ... } } }
        lists = {},
        legend = {
            { look = "projectile", name = "Projectile" }, { look = "modifier", name = "Modifier" }, { look = "multicast", name = "Multicast" },
            { look = "trigger", name = "Trigger" }, { look = "utility", name = "Utility" },
        },
        shop_left = 0,
    },
}
