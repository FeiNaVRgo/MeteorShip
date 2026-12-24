-- The minimap and the waypoints in space, over the HUD, as the run scene writes them every
-- frame (UI_SCREENS.md, A run's views).
return {
    beneath = { "hud" },
    model = {
        ship = { present = true, x = 400, y = -300, turn = 35 },
        camera = { x = 400, y = -300 },
        start = { x = 0, y = 0 },
        chunk_size = 1024,
        explored = 43,
        covered = false,
        enemies = { { x = 900, y = -900, hull = 36 }, { x = -300, y = 500, hull = 140 }, { x = 1800, y = 200, hull = 1500 } },
        landmarks = { { x = -2400, y = -1700, id = "black_hole", name = "Black hole", icon = "hole", color = "#ff7a45ff" } },
        waypoints = {
            { index = 1, x = 600, y = -420, name = "Scrap", color = "#ffb347", shown = true },
            { index = 2, x = -5500, y = 1200, name = "Way back", color = "#7ff3ff", shown = true },
        },
    },
}
