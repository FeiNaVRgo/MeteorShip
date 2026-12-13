-- The HUD's readings, as the run scene writes them every frame (UI_SCREENS.md, The HUD's
-- readings). hud.lua turns them into what the view shows.
local t = 0

return {
    model = {
        hull = { present = true, dead = false, current = 72, max = 100, fraction = 0.72 },
        turrets = {
            { mounted = true, manual = false, icon = "Pinpoint-icon", mana = 0.8, recharge = 0 },
            { mounted = true, manual = true, icon = "Flame-projectile", mana = 0.3, recharge = 0.45 },
            { mounted = false },
        },
        backpack = { carried = 3, slots = 8 },
        abilities = { { name = "Overdrive", key = "SHIFT", readiness = 0.6, remaining = 4.8, active = 0 } },
        wave = 4,
        wave_note = "in 6s",
        time = 312,
        news = { { text = "UNLOCKED spell: Arc Lance" } },
        score = 12480,
        scrap = 140,
        kills = 96,
        best = 48210,
        loadout_open = false,
        loadout_right = 0,
        message = "Picked up Spark.",
    },
    -- the window's size, the clock, and a turret that fires and recharges
    update = function(model, dt, w, h)
        t = t + dt
        model.screen_w, model.screen_h = w, h
        model.time = 312 + t
        local phase = t % 4 / 4
        model.turrets[1].mana = 1 - phase * 0.8
        model.abilities[1].remaining = math.max(0, 4.8 - t % 8)
        model.abilities[1].readiness = 1 - model.abilities[1].remaining / 12
    end,
}
