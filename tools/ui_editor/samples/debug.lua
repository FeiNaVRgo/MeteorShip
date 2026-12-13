-- F1 over a run, as DebugOverlay::write fills it every frame (UI_SCREENS.md, A run's views).
local cells = {}
for row = 1, 12 do
    for column = 1, 16 do
        local d = math.abs(row - 6.5) + math.abs(column - 8.5)
        cells[#cells + 1] = d < 3 and "a" or d < 5 and "l" or d < 6 and "q" or (row + column) % 5 == 0 and "s" or "."
    end
end

return {
    beneath = { "hud" },
    model = {
        frame = 18342, step = 0.0042,
        systems = { { name = "Collision", seconds = 0.0011 }, { name = "Drawing", seconds = 0.0009 }, { name = "BehaviorTrees", seconds = 0.0006 } },
        reports = { { label = "pairs", value = "412" }, { label = "gpu", value = "off" } },
        entities = 812, enemies = 17, projectiles = 133,
        active_chunks = 9, loaded_chunks = 25, queued_chunks = 3, saved_chunks = 140,
        stored_entities = 2210, stored_recipes = 380, stored_kb = 512,
        chunk_size = 1024, chunk_groups = 4, sectors = 2, structures = 3, quadtree_nodes = 96, errors = 0,
        tags = { { x = 300, y = 240, text = "0,0 a" }, { x = 700, y = 240, text = "1,0 a" }, { x = 300, y = 520, text = "0,1 l" } },
        map = {
            columns = 16, rows = 12, cells = table.concat(cells),
            view = { x = 6, y = 4, w = 5, h = 4 },
            groups = { { x = 2, y = 2, w = 4, h = 3 }, { x = 10, y = 7, w = 3, h = 3 } },
            origin = { x = 8, y = 6 },
        },
    },
}
