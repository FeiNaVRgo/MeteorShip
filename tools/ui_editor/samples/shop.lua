-- The shop between waves, as the run scene writes it (UI_SCREENS.md, A run's views), over the HUD.
return {
    beneath = { "hud" },
    model = {
        wave = 4,
        scrap = 140,
        height = 220 + 48 * 4,
        abilities = 1,
        offers = {
            { index = 1, name = "Spark", kind = "PROJECTILE", line = "projectile", fill = "projectile-fill", picture = "Fire-projectile",
              button = "BUY 40", blocked = false },
            { index = 2, name = "Seeker", kind = "PROJECTILE", line = "projectile", fill = "projectile-fill", picture = "Missile-projectile",
              button = "NEED 160", blocked = true },
            { index = 3, name = "Repeater", kind = "TURRET", line = "turret", fill = "turret-fill", picture = "Pinpoint-icon",
              button = "NO MOUNT", blocked = true },
            { index = 4, name = "Phase Shell", kind = "RARE", pips = { {}, {}, {} }, line = "cosmic", fill = "cosmic-fill",
              picture = "Relic-Phase-Shell", button = "SOLD", blocked = true },
        },
        repair = "Hull repair +25%",
        repair_button = "FIX 60",
        repair_blocked = false,
        reroll_button = "REROLL 20",
        reroll_blocked = false,
        message = "",
    },
}
