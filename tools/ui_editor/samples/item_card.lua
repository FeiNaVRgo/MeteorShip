-- An item's card on its own (views include it: the loadout, the pickup prompt, the collection).
return {
    model = {
        card = sample_item("Repeater", "Turret", "Pinpoint-icon", "Fires its spells in turn, quickly.",
            { { name = "SLOTS", value = "3" }, { name = "DELAY", value = "0.2 s" } },
            { { empty = false, line = "projectile", fill = "projectile-fill", picture = "Fire-projectile", slot_style = "" },
              { empty = false, line = "modifier", fill = "modifier-fill", picture = "Pinpoint-speck", slot_style = "" },
              { empty = true, slot_style = "empty" } }),
    },
}
