-- The run report (assets/screens/run_report.xml). The run scene writes into the model, once,
-- whose run it was (pilot_name, file_number, portrait), its numbers, its kills by kind and
-- what it was lost to (UI_SCREENS.md, A run's views); this plays it out: the dark comes
-- down, each number shows and counts up, the kills are scratched in one mark at a time, then
-- LOST TO is stamped on, a tick for every line and mark and a thud for the stamp.

local stats = require("ui.parts.stats")

local floor, max, min = math.floor, math.max, math.min
local function round(x) return floor(x + 0.5) end

-- when what shows (seconds since the report opened)
local INTRO = 0.7       -- the dark comes down, the title and the mugshot
local LINE_GAP = 0.3    -- between two numbers
local COUNT_UP = 0.45   -- a number counting up
local AFTER_LINES = 0.35
local MARKS_FOR = 3.2   -- all the kills' marks together, at most about
local STAMP_WAIT = 0.6
local AFTER_STAMP = 0.45
local ROW = 34          -- a kind's row
local MARK_HEIGHT = 16

local function line_at(i) return INTRO + (i - 1) * LINE_GAP end

-- when everything shows, from what there is and how much room the window gives
local function plan(self)
    local model = self.model
    local numbers, kills = model.numbers or {}, model.kills or {}
    local window_w, window_h = self.view.width, self.view.height
    local numbers_height = max(150, #numbers * 26)
    local fixed = 32 + 44 + 14 + numbers_height + 18 + 30 + 14 + 64 + 14 + 40
    local fit_rows = max(1, floor((window_h - 32 - fixed) / ROW))
    -- a last row tells of the kinds that didn't fit
    local shown_kinds = #kills <= fit_rows and #kills or fit_rows - 1
    local rows = #kills <= fit_rows and max(1, #kills) or fit_rows
    model.numbers_height = numbers_height
    model.rows_height = rows * ROW
    model.height = min(window_h - 16, fixed + rows * ROW)

    -- the marks one row holds: the panel's inside less the icon, name and count
    local inner = min(880, window_w - 32) - 64
    local per_row = stats.capacity(inner - 40 - 10 - 150 - 64, MARK_HEIGHT, MARK_HEIGHT, 0)
    local list, total, more = {}, 0, 0
    for i = 1, shown_kinds do
        local tally = kills[i]
        local marks = min(tally.count, per_row)
        list[i] = { icon = tally.icon, label = string.upper(tally.name), count = tally.count, marks = marks, first = total,
                    shown = 0, count_text = "0", opacity = 0 }
        total = total + marks
    end
    for i = shown_kinds + 1, #kills do more = more + kills[i].count end
    model.rows = list
    self.more_kinds = #kills > shown_kinds and
        string.format("and %d more kinds, %s kills between them", #kills - shown_kinds, stats.thousands(more)) or nil
    model.no_kills = false

    self.total_marks = total
    self.kills_start = line_at(#numbers + 1) + AFTER_LINES
    self.mark_interval = max(0.02, min(0.085, MARKS_FOR / max(1, total)))
    self.stamp_at = self.kills_start + total * self.mark_interval + STAMP_WAIT
    self.done_at = self.stamp_at + AFTER_STAMP
    self.all_kills = 0
    for _, tally in ipairs(kills) do self.all_kills = self.all_kills + tally.count end
end

local function mark_at(self, index) return self.kills_start + index * self.mark_interval end

local function skip(self)
    if not self.skipped and (self.time or 0) < (self.done_at or 0) then self.skipped = true end
end

ui.controller("run_report", {
    initialize = function(self)
        self.time, self.previous, self.tick_cooldown = 0, 0, 0
        self.skipped = false
    end,

    update = function(self, seconds)
        local model = self.model
        if not self.done_at then
            if not model.numbers then return end -- the scene hasn't written the run in yet
            plan(self)
            model.file = string.format("FILE %04d  \u{b7}  %s", model.file_number or 0, string.upper(model.pilot_name or ""))
        end
        self.previous, self.time = self.time, self.time + seconds
        self.tick_cooldown = self.tick_cooldown - seconds
        local t = self.skipped and self.done_at + 60 or self.time
        local function appeared(at) return not self.skipped and at > self.previous and at <= self.time end
        self.t = t
        local ticks = 0

        model.dark = stats.ease(t / 0.6)
        for i = 1, #model.numbers do
            if appeared(line_at(i)) then ticks = ticks + 1 end
        end

        -- the kills, a mark at a time
        local marks_shown = 0
        for index = 0, self.total_marks - 1 do
            local at = mark_at(self, index)
            if appeared(at) then ticks = ticks + 1 end
            if t >= at then marks_shown = marks_shown + 1 end
        end
        local kills_shown = 0
        for _, row in ipairs(model.rows) do
            row.shown = max(0, min(row.marks, marks_shown - row.first))
            local count = row.shown >= row.marks and row.count or row.shown
            kills_shown = kills_shown + count
            row.count_text = stats.thousands(count)
            row.opacity = t >= mark_at(self, row.first) and 1 or 0
        end
        if marks_shown >= self.total_marks then kills_shown = self.all_kills end
        model.kills_opacity = t >= self.kills_start - 0.2 and 1 or 0
        model.kills_text = stats.thousands(kills_shown)
        model.kills_color = kills_shown > 0 and "text" or "label"
        model.no_kills = #model.kills == 0 and t >= self.kills_start
        model.more_kinds = marks_shown >= self.total_marks and self.more_kinds or nil

        -- LOST TO, stamped on
        if appeared(self.stamp_at) then effects.trigger("report_stamp") end
        -- a tick for every line and mark (not too many at once)
        if ticks > 0 and self.tick_cooldown <= 0 then
            effects.trigger("report_tick")
            self.tick_cooldown = 0.04
        end

        -- then the way out (until then, a click shows it all)
        local done = t >= self.done_at
        model.done, model.playing = done, not done
        model.hint_opacity = 0.6 + 0.4 * (0.5 + 0.5 * math.sin(self.time * 3))
    end,

    skip = skip,
    key = function(self, name)
        if name ~= "Escape" and name ~= "Space" and name ~= "Enter" then return end
        skip(self)
        return true
    end,
    restart = function() run.restart() end,
    main_menu = function() run.main_menu() end,

    -- the mugshot on its height chart, lit as the dark comes down
    draw_mugshot = function(self, g, w, h)
        if not self.t then return end
        g:frame(0, 0, w, h, "rule", "background", 4)
        local push = g:push_clip(4, 4, w - 8, h - 8)
        local line, number = h - 4 - 8, 1
        while line > 4 do
            g:rect(4, line, w - 8, 1, number % 3 == 0 and "slot-border" or "rule")
            line, number = line - 8, number + 1
        end
        local light = stats.ease((self.t - 0.2) / 0.5)
        if self.model.portrait then
            g:sprite(self.model.portrait, 4, 4, w - 8, h - 8, stats.scaled(stats.packed("#c8d0d4ff"), 0.35 + 0.65 * light), 2, true)
        end
        g:pop_clip(push)
    end,

    -- the numbers, one line at a time, counting up, with dots leading the eye across
    draw_numbers = function(self, g, w, h)
        local t, numbers = self.t, self.model.numbers
        if not t then return end
        for i, number in ipairs(numbers) do
            local at = line_at(i)
            if t < at then break end
            local y = (i - 1) * 26
            local shown = stats.ease((t - at) / COUNT_UP)
            g:text(0, y + 18, number.name, "label", "label")
            local value = stats.formatted(number.value * shown, number.format)
            local note_w = number.note and g:text_width(number.note, "label-bold") + 12 or 0
            local value_x = w - g:text_width(value, "number") - note_w
            local dot = g:text_width(number.name, "label") + 10
            while dot < value_x - 12 do
                g:rect(dot, y + 16, 2, 2, "rule")
                dot = dot + 8
            end
            g:text(value_x, y + 19, value, "number", "text")
            if number.note and shown >= 1 then
                g:text(w - g:text_width(number.note, "label-bold"), y + 18, number.note, "label-bold", "cyan")
            end
        end
    end,

    draw_kind = function(self, g, w, h, row)
        if row then stats.icon(g, row.icon, 0, 0, w, h) end
    end,

    draw_marks = function(self, g, w, h, row)
        if row then stats.tally(g, 0, (h - MARK_HEIGHT) / 2, w, h, MARK_HEIGHT, 0, row.shown, stats.CHALK) end
    end,

    -- LOST TO, stamped on: white as it hits, shaking, then the ink settles
    draw_stamp = function(self, g, w, h)
        local t, lost = self.t, self.model.lost_to
        if not t or not lost or t < self.stamp_at then return end
        local impact = t - self.stamp_at < 0.12
        local name = string.upper(lost.name)
        local box_w = min(w, 24 + g:text_width("LOST TO", "label-bold") + 16 + 48 + 12 + g:text_width(name, "number-large") + 24)
        local shake = impact and 2 or 0
        local x, y = round((w - box_w) / 2) + shake, shake
        local ink = impact and "white" or stats.BLOOD
        g:outline(x, y, box_w, 56, ink, 3)
        g:outline(x + 5, y + 5, box_w - 10, 46, impact and "#ffffff80" or "#c8465c80", 1)
        local at = x + 24
        g:text(at, y + 34, "LOST TO", "label-bold", ink)
        at = at + g:text_width("LOST TO", "label-bold") + 16
        stats.icon(g, lost.icon, at, y + 6, 48, 44)
        at = at + 48 + 12
        g:text(at, y + 40, name, "number-large", impact and "white" or "worse")
    end,
})
