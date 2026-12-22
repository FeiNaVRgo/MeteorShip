-- "Pick up ..." (assets/screens/pickup_prompt.xml). The run scene writes into the model every
-- frame: x, y (the item, in window pixels), label, room (whether the ship takes it), refusal
-- (why not, when it doesn't), card (the item's, as item_card.xml reads it) and shop_left (the
-- shop's left edge, while it is open).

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
        model.row_x = math.round(model.x - 1200)
        model.row_y = math.round(model.y - 52)
        if model.label ~= self.label or model.refusal ~= self.refusal or not model.line then
            self.label, self.refusal = model.label, model.refusal
            model.line = model.refusal or ("Pick up " .. model.label)
            model.line_color = model.refusal and "worse" or "text"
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
