-- Choosing who flies (assets/screens/pilot_select.xml): the pilot flown last is chosen at
-- first, else the first one that may fly. START flies the chosen pilot in the run slot the
-- run slots screen chose; BACK goes back there (or to the title screen, for a run that isn't
-- kept in a save file).

local pilot_parts = require("ui.parts.pilot_parts")

local function round(x) return math.floor(x + 0.5) end

local WHITE, DIMMED, SILHOUETTE = "#ffffffff", "#c8d0d4ff", "#3a4c58ff"

local function refresh(self)
    local model, tiles, open = self.model, {}, 0
    for i, card in ipairs(self.cards) do
        if not card.locked then open = open + 1 end
        local selected = i == self.selected
        local tint = card.ship_tint
        if card.locked then
            tint = SILHOUETTE
        elseif card.portrait then
            tint = selected and WHITE or DIMMED
        end
        tiles[i] = {
            index = i,
            name = card.name,
            -- the portrait standing on the name (the ship, for a pilot without one)
            picture = card.portrait or card.ship,
            portrait_bottom = card.portrait ~= nil,
            tile_tint = tint,
            tile_state = selected and "selected" or card.locked and "locked" or "",
        }
    end
    model.pilots = tiles
    model.open_count = open .. "/" .. #self.cards
    model.no_pilots = #self.cards == 0
    local shown = self.cards[self.selected]
    model.pilot = shown
    model.locked_hint = shown and shown.locked and ("LOCKED  -  " .. shown.locked_hint) or nil
    model.cannot_start = not shown or shown.locked
end

ui.controller("pilot_select", {
    initialize = function(self)
        local setup = game.run_setup
        -- locked or not in the save file this run goes into
        self.cards = pilots.cards(setup.profile > 0 and setup.profile or nil)
        for _, card in ipairs(self.cards) do pilot_parts.prepare(card) end
        local flown, first
        for i, card in ipairs(self.cards) do
            if not card.locked then
                first = first or i
                if card.id == setup.pilot then flown = i end
            end
        end
        self.selected = flown or first or 1
        self.time = 0
        refresh(self)
    end,

    update = function(self, seconds)
        self.time = self.time + seconds
        -- the list a quarter of the panel (280 to 380 wide); the upper parts 56 % of the height
        local left = math.max(280, math.min(380, round((self.panel.width - 32) * 0.25)))
        if left ~= self.left_width then
            self.left_width = left
            self.left.pref_width = left
        end
        local top = round((self.right.height - 12) * 0.56)
        if top > 0 and top ~= self.top_height then
            self.top_height = top
            self.top.pref_height = top
        end
    end,

    pick = function(self, event)
        self.selected = event.item.index
        refresh(self)
    end,
    start = function(self)
        local card = self.cards[self.selected]
        if not card or card.locked then return end
        game.run_setup.pilot = card.id
        game.scene_manager:change_scene("main")
    end,
    -- back to the run slots the run was going into, if it was going into one
    back = function() game.scene_manager:change_scene(game.run_setup.profile > 0 and "run_slots" or "main_menu") end,

    draw_wall = function(self, g, w, h) pilot_parts.draw_wall(self, g, w, h) end,
    draw_field = function(self, g, w, h) pilot_parts.draw_field(self, g, w, h) end,
})
