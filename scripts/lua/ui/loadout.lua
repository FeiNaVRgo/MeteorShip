-- TAB: the loadout (assets/screens/loadout.xml). The run scene writes the mounts, their
-- slots, the backpack and the lists into the model every frame; this colours each slot as its
-- item looks and by the drag going on, shows the card of what is dragged or hovered, and
-- moves, swaps and throws through the run (Lua's `run`, UI_SCREENS.md).

local HELP = "Drag to move. Drag out of the panel to throw away. Click A/M to switch aim."
local MESSAGE_SECONDS = 6

-- two slots are the same place (the model's slot tables are written again every frame)
local function same(a, b)
    return a ~= nil and b ~= nil and a.collection == b.collection and a.index == b.index and a.turret == b.turret
end

local function place_of(slot) return { collection = slot.collection, index = slot.index, turret = slot.turret } end

-- a slot's classes, "empty" and the drag's part in it, and the colours its item looks like
-- (slot.kind: "projectile"... "turret"), unless the drag or the mouse gives it others
local function style(self, slot)
    local part
    if same(slot, self.source) then part = "source"
    elseif same(slot, self.target) then part = self.target_ok and "ok" or "refused" end
    slot.state = (slot.full and "" or "empty") .. (part and " " .. part or "")
    -- (false: none of its own, what the stylesheet says)
    local own = slot.full and not part and not same(slot, self.hover)
    slot.line = own and slot.kind
    slot.fill = own and slot.kind .. "-fill"
    slot.uses_style = slot.used_up and "out" or ""
end

local function say(self, message)
    if message and message ~= "" then self.message, self.message_at = message, self.time end
end

local function style_all(self, slots)
    for _, slot in ipairs(slots) do style(self, slot) end
end

ui.controller("loadout", {
    initialize = function(self)
        self.time = 0
        -- the LOADOUT control closes it too (Settings -> KEYBINDS)
        local input = controls and controls.input("loadout")
        if input then self.close_key.text = controls.label(input) end
    end,

    update = function(self, seconds)
        self.time = self.time + seconds
        local model = self.model
        if not model.mounts then return end
        for _, mount in ipairs(model.mounts) do
            style(self, mount)
            mount.aim_style = mount.manual and "manual" or ""
            style_all(self, mount.slots)
        end
        style_all(self, model.backpack)
        for _, list in ipairs(model.lists) do style_all(self, list.slots) end

        -- the card of what is dragged, else of what the mouse is over, beside the panel
        local shown = self.source or (self.hover ~= nil and self.hover.full and self.hover or nil)
        if not same(shown, self.card_of) then
            self.card_of = shown and place_of(shown)
            model.card = shown and run.card(shown) or nil
        end
        local panel = self.panel
        model.card_x = math.floor(panel.x + panel.width + 12)
        model.card_y = math.max(6, math.min(panel.y, self.view.height - self.card.height - 6))

        local recent = self.message and self.time - self.message_at < MESSAGE_SECONDS
        model.status = recent and self.message or HELP
        model.status_color = recent and "text-dim" or "label"
    end,

    -- the model's own slot table (written again in place every frame), so `full` stays current
    enter = function(self, event) self.hover = event.item end,
    leave = function(self, event)
        if same(self.hover, event.item) then self.hover = nil end
    end,

    -- a full slot can be dragged: the payload is its place; under the mouse, its picture
    drag = function(self, event)
        local slot = event.item
        if not slot or not slot.full then return nil end
        self.source = place_of(slot)
        return self.source, { image = slot.picture, border = "cyan", fill = slot.kind .. "-fill" }
    end,
    -- over a slot: lit if the item may go there, red if not
    drag_over = function(self, event)
        local slot = event.item
        if not same(slot, self.target) then
            self.target = place_of(slot)
            self.target_ok = same(slot, event.payload) or run.can_move(event.payload, slot)
        end
        return self.target_ok
    end,
    drag_exit = function(self, event)
        if same(self.target, event.item) then self.target = nil end
    end,
    -- let go on a slot: moved there (swapping), or it says why not
    drop = function(self, event)
        local slot = event.item
        self.target = nil
        if same(slot, event.payload) then return true end -- put back where it was
        say(self, (run.move(event.payload, slot)))
        self.card_of = nil
        return true
    end,
    -- let go anywhere else: out of the panel (and off the shop) throws it away
    drag_done = function(self, event)
        self.source, self.target, self.card_of = nil, nil, nil
        if event.value then return end
        local x, y, panel = event.x, event.y, self.panel
        local over_panel = x >= panel.x - 12 and y >= panel.y - 12 and x < panel.x + panel.width + 12 and y < panel.y + panel.height + 12
        local over_shop = self.model.shop_left ~= nil and x >= self.model.shop_left
        if over_panel or over_shop then
            say(self, "Drop it on a slot, or out of the panel to throw it away.")
            return
        end
        run.throw(event.payload, x, y)
    end,

    -- the relics' board, over this one (scripts/lua/ui/reactor.lua)
    reactor = function() run.reactor.show(true) end,

    toggle_aim = function(self, event)
        run.toggle_aim(event.item.index)
        self.card_of = nil -- its card says how it aims
    end,
})
