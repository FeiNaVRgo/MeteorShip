-- "Pick up ..." (assets/screens/pickup_prompt.xml). The run scene writes into the model every
-- frame: x, y (the item, in window pixels), label, room (a free slot or mount for it),
-- card (the item's, as item_card.xml reads it) and shop_left (the shop's left edge, while
-- it is open).

local CARD = 272 -- the card's width

ui.controller("pickup_prompt", {
    -- the PICK UP control's key (Settings -> KEYBINDS)
    initialize = function(self)
        local input = controls and controls.input("interact")
        if input then self.pick_key.text = controls.label(input) end
    end,
    update = function(self)
        local model = self.model
        if not model.x then return end
        local strip = self.strip
        -- the strip 52 above the item, its middle over it
        model.row_x = math.floor(model.x - 1200 + 0.5)
        model.row_y = math.floor(model.y - 52 + 0.5)
        if model.label ~= self.label or model.room ~= self.room then
            self.label, self.room = model.label, model.room
            model.line = model.room and ("Pick up " .. model.label) or ("No room for " .. model.label .. " - throw something out")
            model.line_color = model.room and "text" or "worse"
        end
        -- its card to the right, unless that runs off the window or over the shop
        local right_edge = model.x + strip.width / 2 + 8 + CARD
        local left = right_edge > self.view.width - 6 or (model.shop_left ~= nil and right_edge > model.shop_left)
        local card = model.card ~= nil
        model.card_left, model.card_right = card and left, card and not left
        -- and on the window, top to bottom
        local top = model.row_y
        local height = (left and self.left_card or self.right_card).height
        local shift = 0
        if top < 6 then shift = 6 - top end
        if top + height > self.view.height - 6 then shift = math.max(6 - top, self.view.height - 6 - height - top) end
        model.card_shift = shift
    end,
})
