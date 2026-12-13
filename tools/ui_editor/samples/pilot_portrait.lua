-- A pilot's file part on its own (the pilot screen and the collection include it), with a
-- card from pilots.cards made ready as those views do, and their controller's canvases lent
-- to it (they draw with ui.parts.pilot_parts).
local pilot_parts = require("ui.parts.pilot_parts")
local card = pilots.cards()[2]
pilot_parts.prepare(card)

ui.controller("pilot_portrait", {
    initialize = function(self) self.time = 0 end,
    update = function(self, seconds) self.time = self.time + seconds end,
    draw_wall = function(self, g, w, h) pilot_parts.draw_wall(self, g, w, h) end,
    draw_field = function(self, g, w, h) pilot_parts.draw_field(self, g, w, h) end,
})

return { model = { pilot = card } }
