-- "Pick up ..." over the item in reach, with its card (UI_SCREENS.md, A run's views).
return {
    beneath = { "hud" },
    model = {
        x = 520, y = 360,
        label = "Pick up Spark",
        room = true,
        card = sample_item("Spark", "Projectile", "Fire-projectile", "A quick bolt of light.",
            { { name = "DAMAGE", value = "6" }, { name = "SPEED", value = "900" }, { name = "MANA", value = "4" } }),
    },
}
