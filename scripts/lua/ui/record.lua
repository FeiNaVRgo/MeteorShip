-- A save file's RECORD (assets/screens/record.xml), from saves.record: the numbers count up
-- when it opens, the walls fill with marks, the last runs' bars grow. BACK or Escape go back
-- to the run slots.

local stats = require("ui.parts.stats")

local floor, max, min = math.floor, math.max, math.min
local function round(x) return floor(x + 0.5) end

local GAP = 12           -- between the parts
local SECTION_TITLE = 34 -- a part's title strip
local SETTLED = 3        -- seconds after which nothing counts up any more

-- how far a number has counted up, `delay` seconds after the screen opened
local function counted(self, delay) return stats.ease((self.time - delay) / 0.9) end

local function back() game.scene_manager:change_scene("run_slots") end

-- the counting numbers' texts as they are now
local function count_up(self)
    local record, model = self.record, self.model
    for i, row in ipairs(model.numbers) do
        local number = record.numbers[i]
        local shown = counted(self, 0.1 + 0.05 * (i - 1))
        row.shown = stats.formatted(number.value * shown, number.format)
        row.note_shown = shown >= 1 and number.note or nil
    end
    model.kills_note = stats.thousands(record.total_kills * counted(self, 0.2)) .. " IN ALL"
    for i, card in ipairs(model.kill_cards) do
        if card.known then card.shown = stats.thousands(card.count * counted(self, 0.25 + 0.04 * (i - 1))) end
    end
end

-- which of the record's lists fit the parts as they are laid out now; true when that changed
local function fit(self)
    local record, model = self.record, self.model
    local changed = false

    -- SERVICE: its numbers down to about 60 % of its height
    local fits = max(1, floor((self.service.height * 0.62 - SECTION_TITLE - 4) / 26) + 1)
    if fits ~= self.numbers_fit then
        self.numbers_fit = fits
        changed = true
        local rows = {}
        for i = 1, min(fits, #record.numbers) do
            rows[i] = { name = record.numbers[i].name, color = record.numbers[i].value > 0 and "text" or "label" }
        end
        model.numbers = rows
    end

    -- KILLS: as many columns as keep the cards at least 128 wide, more to keep them 88 tall
    local count = #record.kills
    local width, height = self.kills_box.width - 20, self.kills_box.height - SECTION_TITLE - 14
    local columns = min(count, max(1, floor((width + 8) / 136)))
    local lines, cell = 1, 0
    if count > 0 then
        lines = (count + columns - 1) // columns
        cell = floor((height - (lines - 1) * 8) / lines)
        while cell < 88 and columns < count do
            columns = columns + 1
            lines = (count + columns - 1) // columns
            cell = floor((height - (lines - 1) * 8) / lines)
        end
    end
    cell = min(cell, 150)
    local tile_w = floor((width - (columns - 1) * 8) / columns)
    local shown = min(count, columns * max(0, floor((height + 8) / (cell + 8))))
    if tile_w ~= model.tile_w or cell ~= model.tile_h or shown ~= #model.kill_cards then
        model.tile_w, model.tile_h = tile_w, cell
        changed = true
        local cards = {}
        for i = 1, shown do
            local tally = record.kills[i]
            local known = tally.count > 0
            cards[i] = {
                icon = tally.icon,
                known = known,
                count = tally.count,
                state = known and "known" or "",
                label = known and string.upper(tally.name) or "???",
                shown = known and "0" or "-",
            }
        end
        model.kill_cards = cards
    end

    -- CAUSE OF DEATH: the rows that fit, then how many more
    local rows_fit = max(0, floor((self.causes_box.height - SECTION_TITLE - 2 - 6) / 36))
    if rows_fit ~= self.causes_fit then
        self.causes_fit = rows_fit
        local rows = {}
        for i = 1, min(rows_fit, #record.causes) do
            local cause = record.causes[i]
            rows[i] = { index = i, icon = cause.icon, count = cause.count, label = string.upper(cause.name),
                        count_text = stats.thousands(cause.count) }
        end
        model.cause_rows = rows
        local more = #record.causes - #rows
        model.more_causes = more > 0 and string.format("and %d more", more) or nil
    end
    return changed
end

ui.controller("record", {
    initialize = function(self)
        local index = saves.selected()
        if not index and game.run_setup.profile > 0 then index = game.run_setup.profile end
        self.record = index and saves.record(index)
        self.time = 0
        local record, model = self.record, self.model
        if not record then return end
        model.title = string.upper(record.name)
        model.note = string.format("FILE %04d  \u{b7}  OPENED %s", record.file_number, record.created)
        model.deaths_text = stats.thousands(record.deaths)
        model.deaths_color = record.deaths > 0 and "worse" or "label"
        model.numbers, model.kill_cards, model.cause_rows = {}, {}, {}
        model.no_kinds = #record.kills == 0
        model.no_causes = #record.causes == 0
        model.runs_note = #record.runs > 0 and tostring(#record.runs) or nil

        local pilots = {}
        for i, pilot in ipairs(record.pilots) do
            local row = { picture = pilot.picture, lock_style = pilot.locked and "locked" or "" }
            if pilot.locked then
                row.tint, row.title, row.title_color = stats.SILHOUETTE, "???", "slot-border"
                row.line1, row.line1_font = "Not cleared to fly.", "small"
            else
                row.tint, row.title, row.title_color = pilot.tint, string.upper(pilot.name), "text"
                if pilot.runs == 0 then
                    row.line1, row.line1_font = "Never flown.", "small"
                else
                    row.line1, row.line1_font = string.format("%d RUNS  \u{b7}  %d LOST", pilot.runs, pilot.deaths), "label"
                    row.line2 = string.format("BEST WAVE %d  \u{b7}  %s FLOWN", pilot.best_wave, stats.long_time(pilot.time))
                end
            end
            pilots[i] = row
        end
        model.pilot_rows = pilots
    end,

    update = function(self, seconds)
        -- nothing to show (the save file went away)
        if not self.record then
            back()
            return
        end
        self.time = self.time + seconds
        local model = self.model
        -- SERVICE 27 % of the panel (300 to 400 wide); KILLS 54 % of the rest; the upper parts 56 % high
        local inner = self.panel.width - 32
        local left = max(300, min(400, round(inner * 0.27)))
        local middle = round((inner - left - 2 * GAP) * 0.54)
        local upper = round((self.middle.height - GAP) * 0.56)
        if left ~= self.left_w then
            self.left_w = left
            self.service.pref_width = left
        end
        if middle ~= self.middle_w then
            self.middle_w = middle
            self.middle.pref_width = middle
        end
        if upper > 0 and upper ~= self.upper_h then
            self.upper_h = upper
            self.kills_box.pref_height = upper
            self.pilots_box.pref_height = upper
        end
        model.cause_name_w = min(170, floor(self.middle.width * 0.32))
        -- the numbers count up while the screen opens (and are written again when what fits changes)
        if fit(self) or self.time < SETTLED + seconds then count_up(self) end
    end,

    back = back,
    key = function(self, name)
        if name ~= "Escape" then return end
        back()
        return true
    end,

    -- the wall under SHIPS LOST: rows of bricks, faint, and a mark scratched over them for every ship
    draw_wall = function(self, g, w, h)
        if h <= 24 or not self.record then return end
        g:rect(0, 0, w, h, "panel-fill")
        local row = 0
        while row < h do
            g:rect(0, row, w, 1, "rule")
            local joint = (row // 22) % 2 == 0 and 0 or 32
            while joint < w do
                g:rect(joint, row, 1, 22, "rule")
                joint = joint + 64
            end
            row = row + 22
        end
        local deaths = self.record.deaths
        local capacity = stats.capacity(w - 28, h - 24, 22, 12)
        local marks = min(deaths, capacity)
        local shown = floor(marks * counted(self, 0.5))
        stats.tally(g, 14, 12, w - 14, h - 12, 22, 12, shown, stats.CHALK)
        if deaths == 0 then
            local words = "Nothing scratched here yet."
            g:text(round((w - g:text_width(words, "small")) / 2), round((h + g:cap("small")) / 2), words, "small", "label")
        elseif deaths > capacity and shown >= marks then
            local more = "+" .. stats.thousands(deaths - capacity) .. " MORE"
            g:text(w - 10 - g:text_width(more, "label"), h - 10, more, "label", stats.CHALK)
        end
    end,

    -- a kind's icon on its card (an unknown kind dark)
    draw_kind = function(self, g, w, h, card)
        if card then stats.icon(g, card.icon, 0, 0, w, h, not card.known) end
    end,

    draw_cause = function(self, g, w, h, row)
        if row then stats.icon(g, row.icon, 0, 0, w, h) end
    end,

    -- a cause's marks, one for every ship it destroyed
    draw_cause_marks = function(self, g, w, h, row)
        if not row then return end
        local capacity = stats.capacity(w - 8, 16, 16, 0)
        local marks = min(row.count, capacity)
        local shown = floor(marks * counted(self, 0.4 + 0.08 * (row.index - 1)))
        stats.tally(g, 0, (h - 16) / 2, w - 8, h, 16, 0, shown, stats.scaled(stats.packed("worse"), 0.85))
    end,

    runs_hover = function(self, event) self.runs_mouse = event.x - event.node.x end,
    runs_leave = function(self) self.runs_mouse = nil end,

    -- LAST RUNS: how far each got, as bars; the hovered one's file below (else the last one's)
    draw_runs = function(self, g, w, h)
        local runs = self.record and self.record.runs or {}
        if #runs == 0 then
            local words = "No run has ended yet."
            g:text(round((w - g:text_width(words, "small")) / 2), round((h + g:cap("small")) / 2), words, "small", "label")
            return
        end
        local DETAIL = 62
        local cx, cy, cw, ch = 40, 10, w - 52, h - 20 - DETAIL
        if ch <= 20 then return end
        local most, best = 1, 1
        for i, run in ipairs(runs) do
            if run.wave >= most then most, best = run.wave, i end
        end
        -- a faint line every five waves (every one when there are few)
        local step = most <= 6 and 1 or most <= 30 and 5 or 10
        for wave = step, most, step do
            local y = round(cy + ch - ch * wave / most)
            g:rect(cx, y, cw, 1, "rule")
            local mark = tostring(wave)
            g:text(cx - 8 - g:text_width(mark, "label"), y + 5, mark, "label", "slot-border")
        end
        g:rect(cx, cy + ch, cw, 2, "slot-border")
        local slot = floor(cw / max(#runs, 12))
        local bar_w = max(2, slot - 4)
        local hovered
        for i, run in ipairs(runs) do
            local grown = counted(self, 0.3 + 0.02 * (i - 1))
            local bar_h = max(2, round(ch * run.wave / most * grown))
            local x = cx + (i - 1) * slot
            local over = self.runs_mouse ~= nil and self.runs_mouse >= x and self.runs_mouse < x + slot
            if over then hovered = i end
            g:rect(x + 2, cy + ch - bar_h, bar_w, bar_h, over and "text" or i == #runs and "cyan" or "cyan-mid")
            if i == best then g:rect(x + 2, cy + ch - bar_h - 4, bar_w, 2, "warn") end
        end
        local shown = runs[hovered or #runs]
        local y = cy + ch + 12
        local width = w - 28
        local first = stats.fitting(g, "label", { (hovered and "" or "LAST  ") .. string.upper(shown.pilot_name),
            "WAVE " .. shown.wave, stats.thousands(shown.score) .. " PTS", stats.thousands(shown.kills) .. " KILLS",
            stats.long_time(shown.time) }, width)
        g:text(14, y + 14, first, "label", hovered and "text" or "label")
        g:text(14, y + 33, stats.fitting(g, "label", { "LOST TO " .. string.upper(shown.lost_to) }, width), "label",
            hovered and "worse" or stats.scaled(stats.packed("worse"), 0.7))
        g:text(14, y + 52, shown.ended_at, "label", "slot-border")
    end,
})
