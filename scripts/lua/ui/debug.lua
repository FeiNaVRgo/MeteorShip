-- F1 (assets/screens/debug.xml). Every frame the run scene writes into the model: frame and
-- step (smoothed seconds), systems (the slowest: name, seconds), reports (what systems say of
-- themselves: label, value), the world's counts, tags (the chunks on screen: x, y, text) and
-- map (the chunks around the view; UI_SCREENS.md lists it all). This writes the lines and
-- draws the tags and the map.

local MAP_PITCH, MAP_CELL = 10, 9 -- a map cell and the gap after it; a cell
local EDGE = 2                     -- room round the map for the outlines

-- what a chunk is, by its letter in map.cells: active, loaded, queued, stored, else nothing
local CELL_COLORS = { a = "#46d2ffff", l = "#f0b43cff", q = "#be6effff", s = "#467d5fff" }
local NOTHING = "#2d323eff"

local function line(text, style) return { text = text, style = style or "" } end

ui.controller("debug", {
    update = function(self)
        local m = self.model
        if not m.frame then return end
        local lines = {
            line(string.format("Frame  %.2f ms (%.0f fps)", m.frame * 1000, m.frame > 0 and 1 / m.frame or 0), "lit"),
            line(string.format("Step   %.2f ms", m.step * 1000), "lit"),
        }
        for _, system in ipairs(m.systems) do lines[#lines + 1] = line(string.format("  %-13s%.2f ms", system.name, system.seconds * 1000)) end
        for _, report in ipairs(m.reports) do lines[#lines + 1] = line(string.format("%-12s%s", report.label, report.value)) end
        local more = {
            string.format("Entities    %d", m.entities),
            string.format("Enemies     %d", m.enemies),
            string.format("Projectiles %d", m.projectiles),
            string.format("Chunks      %d active, %d loaded", m.active_chunks, m.loaded_chunks),
            string.format("            %d queued, %d stored", m.queued_chunks, m.saved_chunks),
            string.format("Stored      %d whole, %d recipes", m.stored_entities, m.stored_recipes),
            string.format("            %d KB+", m.stored_kb),
            string.format("Chunk size  %.0f px, %d groups", m.chunk_size, m.chunk_groups),
            string.format("Sectors     %d, %d structures", m.sectors, m.structures),
            string.format("Quadtrees   %d nodes", m.quadtree_nodes),
            string.format("Errors      %d", m.errors),
        }
        for _, text in ipairs(more) do lines[#lines + 1] = line(text) end
        m.lines = lines

        local map = m.map
        m.has_map = map ~= nil and map.columns > 0
        if m.has_map then
            m.map_w = map.columns * MAP_PITCH + 2 * EDGE
            m.map_h = map.rows * MAP_PITCH + 2 * EDGE
        end
    end,

    -- a tag at each chunk's top-left corner on screen: where, what state, what made it, what it keeps
    draw_tags = function(self, g)
        for _, tag in ipairs(self.model.tags or {}) do
            local width = g:text_width(tag.text, "mono") + 8
            local x, y = math.floor(tag.x + 0.5), math.floor(tag.y + 0.5)
            g:rect(x, y, width, 16, "#00000096")
            g:text(x + 4, y + 8 + math.floor(g:cap("mono") / 2 + 0.5), tag.text, "mono", "cyan")
        end
    end,

    -- the chunks around the view as cells; the view outlined white, chunk groups in amber, a
    -- white dot where the run started
    draw_map = function(self, g)
        local map = self.model.map
        if not map then return end
        local cells, columns = map.cells, map.columns
        for row = 0, map.rows - 1 do
            for column = 0, columns - 1 do
                local letter = cells:sub(row * columns + column + 1, row * columns + column + 1)
                g:rect(EDGE + column * MAP_PITCH, EDGE + row * MAP_PITCH, MAP_CELL, MAP_CELL, CELL_COLORS[letter] or NOTHING)
            end
        end
        local view = map.view
        g:outline(EDGE + view.x * MAP_PITCH - 2, EDGE + view.y * MAP_PITCH - 2, view.w * MAP_PITCH + 3, view.h * MAP_PITCH + 3, "white", 1)
        if map.origin then
            g:rect(EDGE + map.origin.x * MAP_PITCH + 3, EDGE + map.origin.y * MAP_PITCH + 3, MAP_CELL - 6, MAP_CELL - 6, "white")
        end
        for _, group in ipairs(map.groups) do
            g:outline(EDGE + group.x * MAP_PITCH - 1, EDGE + group.y * MAP_PITCH - 1, group.w * MAP_PITCH + 1, group.h * MAP_PITCH + 1, "warn", 1)
        end
    end,
})
