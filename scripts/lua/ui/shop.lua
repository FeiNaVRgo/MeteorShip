-- The shop between waves (assets/screens/shop.xml). The run scene fills the model every
-- frame; the buttons ask the run for what they do (Lua's `run`, there while a run is on).

ui.controller("shop", {
    update = function(self)
        local model = self.model
        -- under the HUD's status column (each ability past the first makes it a row taller)
        -- when the window has the room, else as high as it must
        local height, window = model.height or 0, self.view.height
        local column = 236 + 34 * math.max(0, (model.abilities or 0) - 1)
        model.top = math.max(16, math.min(math.max((window - height) / 2, column), window - height - 16))
    end,
    buy = function(self, event) run.buy(event.item.index) end,
    repair = function() run.repair() end,
    reroll = function() run.reroll() end,
    next_wave = function() run.next_wave() end,
})
