-- COLLECTION (assets/screens/collection.xml): the pilots and the items there are, by kind, and
-- for each whether the save file has it (LOCKED, with what unlocks it), has it but never
-- found one in a run (NOT FOUND YET) or has found one (FOUND). Escape closes a pilot's file,
-- else goes back to the run slots.

local pilot_parts = require("ui.parts.pilot_parts")

local round = math.round

local STATE_TEXT = { locked = "LOCKED", found = "FOUND", unlocked = "NOT FOUND YET" }
-- the tab shown last, kept for the next visit
local last_tab = "spells"

local function unlocked(list)
    local count = 0
    for _, entry in ipairs(list) do
        if entry.state ~= "locked" then count = count + 1 end
    end
    return count
end

local function refresh(self)
    local model, lists = self.model, self.lists
    local tabs = {}
    -- so they fit: narrower letters for more than three, and for more than four only the names
    -- (the line under them says how many of the open one are unlocked)
    local narrow = #lists.tabs > 3 and " narrow" or ""
    for i, tab in ipairs(lists.tabs) do
        local list = lists[tab.key]
        local label = #lists.tabs > 4 and tab.name or string.format("%s %d/%d", tab.name, unlocked(list), #list)
        tabs[i] = { index = i, label = label,
                    style = (tab.key == self.tab_key and "tab-active" or "tab") .. narrow }
    end
    model.tabs = tabs

    local list = lists[self.tab_key]
    local pilots = self.tab_key == "pilots"
    local found = 0
    local entries = {}
    for i, entry in ipairs(list) do
        local locked = entry.state == "locked"
        if entry.state == "found" then found = found + 1 end
        local row = {
            index = i,
            state = entry.state,
            locked = locked,
            shown_name = locked and "???" or entry.name,
            state_text = STATE_TEXT[entry.state],
            -- the pilots' rows end in INFO (a locked one's in nothing)
            info = pilots and not locked,
            info_gap = pilots and locked,
            entry = entry,
        }
        if not locked then
            -- an item's box in the colours it looks like; a pilot's picture in its ship's colour
            local item = entry.item
            if item then row.line, row.fill = item.line, item.fill end
            row.picture = item and item.picture or entry.picture
            row.tint = entry.tint
        end
        -- how to unlock it, or what a pilot is like, as its tooltip
        if locked and entry.detail ~= "" then
            row.tip = "To unlock: " .. entry.detail
        elseif pilots and entry.detail ~= "" then
            row.tip = entry.detail
        end
        entries[i] = row
    end
    model.entries = entries
    model.summary = string.format("%d of %d unlocked, %d found", unlocked(list), #list, found)
    model.card = nil
end

local function close_file(self)
    self.model.file_open = false
    self.model.pilot = nil
end

ui.controller("collection", {
    initialize = function(self)
        -- the save file the menus are in, else the one the last run was in
        local index = saves.selected()
        if not index and game.run_setup.profile > 0 then index = game.run_setup.profile end
        local file = index and saves.file(index)
        self.model.title = file and ("COLLECTION  -  " .. file.name) or "COLLECTION"
        self.lists = collection.list(index)
        for _, pilot in ipairs(self.lists.pilots) do pilot_parts.prepare(pilot.card) end
        self.tab_key = last_tab
        self.time = 0
        refresh(self)
    end,

    update = function(self, seconds)
        self.time = self.time + seconds
        local model = self.model
        if model.card then
            -- on the screen, whatever the row's place
            local screen = self.view
            model.card_x = math.max(6, math.min(self.card_x, screen.width - self.card.width - 6))
            model.card_y = math.max(6, math.min(self.card_y, screen.height - self.card.height - 6))
        end
        if model.file_open then
            -- the portrait 40 % of the file (300 to 560 wide); the ship 46 % of the right side
            local portrait = math.max(300, math.min(560, round((self.file.width - 32) * 0.4)))
            if portrait ~= self.portrait_width then
                self.portrait_width = portrait
                self.file_portrait.pref_width = portrait
            end
            local ship = round((self.file_right.height - 12) * 0.46)
            if ship > 0 and ship ~= self.ship_height then
                self.ship_height = ship
                self.file_ship.pref_height = ship
            end
        end
    end,

    tab = function(self, event)
        local key = self.lists.tabs[event.item.index].key
        if key == self.tab_key then return end
        self.tab_key, last_tab = key, key
        close_file(self)
        refresh(self)
    end,

    -- a found or unlocked item's card beside its row
    enter = function(self, event)
        local row = event.item
        if row.locked or not row.entry.item then return end
        local model = self.model
        model.card = row.entry.item
        self.card_x = round(self.panel.x + self.panel.width + 8)
        self.card_y = round(event.node.y)
        model.card_x, model.card_y = self.card_x, self.card_y
        self.card_row = row
    end,
    leave = function(self, event)
        if self.card_row == event.item then
            self.model.card = nil
            self.card_row = nil
        end
    end,

    info = function(self, event)
        self.model.pilot = event.item.entry.card
        self.model.file_open = true
    end,
    close_file = close_file,
    back = function() game.scene_manager:change_scene("run_slots") end,

    key = function(self, name)
        if name ~= "Escape" then return end
        if self.model.file_open then close_file(self) else self:back() end
        return true
    end,

    draw_wall = function(self, g, w, h) pilot_parts.draw_wall(self, g, w, h) end,
    draw_field = function(self, g, w, h) pilot_parts.draw_field(self, g, w, h) end,
})
