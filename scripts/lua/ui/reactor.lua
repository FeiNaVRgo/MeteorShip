-- The reactor board (assets/screens/reactor.xml), over the loadout. The run scene writes the
-- sockets, the places for links and sockets, the shapes and the prices into the model every
-- frame; this works out where each spot is, draws the links, and changes the board through the
-- run (Lua's `run.reactor`, UI_SCREENS.md).

local STEP = 60        -- px between two neighbouring spots
local MIDDLE_X, MIDDLE_Y = 180, 204 -- the middle socket's, in the board
local SOCKET, LINK, SPOT = 36, 12, 22 -- how big each is drawn
local HELP = "Drag a relic to move it. Click a dot to link two sockets."
local MESSAGE_SECONDS = 6

-- the middle of a spot on the board's grid (src/game/Run/Reactor.h)
local function center(q, r)
    return math.floor(MIDDLE_X + q * STEP * 0.866 + 0.5), math.floor(MIDDLE_Y + (r - q / 2) * STEP + 0.5)
end

local function put(item, x, y, size) item.x, item.y = x - size / 2, y - size / 2 end

local function say(self, message)
    if message ~= "" then self.message, self.message_at = message, self.time end
end

-- a relic's slot, on the board or in the hold: its colours, unless the drag or the mouse gives
-- it others (as the loadout's)
local function style(self, slot)
    local part
    if slot.full and slot.relic == self.dragged then part = "source"
    elseif self.over and slot.q == self.over.q and slot.r == self.over.r then part = "ok" end
    slot.state = (slot.full and "" or "empty") .. (part and " " .. part or "")
    local own = slot.full and not part and slot.relic ~= self.hover
    slot.line = own and slot.kind
    slot.fill = own and slot.kind .. "-fill"
end

-- fills the area inside the corners, two rows of pixels at a time
local function fill_shape(g, corners, color)
    local points = {}
    for i, corner in ipairs(corners) do points[i] = { center(corner.q, corner.r) } end
    local top, bottom = math.huge, -math.huge
    for _, point in ipairs(points) do top, bottom = math.min(top, point[2]), math.max(bottom, point[2]) end
    for y = top, bottom - 1, 2 do
        local crossings = {}
        for i, a in ipairs(points) do
            local b = points[i % #points + 1]
            if (a[2] <= y) ~= (b[2] <= y) then
                crossings[#crossings + 1] = a[1] + (y - a[2]) / (b[2] - a[2]) * (b[1] - a[1])
            end
        end
        table.sort(crossings)
        for i = 1, #crossings - 1, 2 do g:rect(crossings[i], y, crossings[i + 1] - crossings[i], 2, color) end
    end
end

-- The origins' buttons, each with how many of its shapes are closed, and what the shapes of the
-- one picked do. Until the player picks one it is the one they have most of; one whose shape was
-- just closed is picked by itself.
local function show_shapes(self, model)
    local had = self.shapes_had
    self.shapes_had = {}
    local most
    for _, origin in ipairs(model.origins) do
        self.shapes_had[origin.look] = origin.shapes
        if had and origin.shapes > had[origin.look] then self.picked = origin.look end
        if not most or origin.shapes > most.shapes or (origin.shapes == most.shapes and origin.relics > most.relics) then most = origin end
    end
    local picked = self.picked or most.look
    for _, origin in ipairs(model.origins) do
        origin.count = origin.shapes > 0 and tostring(origin.shapes) or ""
        origin.fill = origin.look .. "-fill"
        origin.line = origin.look == picked and origin.look or nil
        origin.state = origin.look == picked and "picked" or ""
    end
    local powers = {}
    for _, power in ipairs(model.powers) do
        if power.look == picked then
            power.line, power.fill = power.active and picked or "rule", power.active and picked .. "-fill" or nil
            power.title_color, power.text_color = power.active and picked or "text-dim", power.active and "text" or "label"
            powers[#powers + 1] = power
        end
    end
    model.picked, model.picked_text = picked, picked:upper()
    model.picked_powers, model.no_powers = powers, #powers == 0
end

ui.controller("reactor", {
    initialize = function(self) self.time = 0 end,

    update = function(self, seconds)
        self.time = self.time + seconds
        local model = self.model
        if not model.sockets then return end

        for _, socket in ipairs(model.sockets) do
            local x, y = center(socket.q, socket.r)
            put(socket, x, y, SOCKET)
            style(self, socket)
        end
        for _, relic in ipairs(model.hold) do style(self, relic) end
        for _, link in ipairs(model.links) do
            local x, y = center(link.q, link.r)
            local x2, y2 = center(link.q2, link.r2)
            put(link, math.floor((x + x2) / 2), math.floor((y + y2) / 2), LINK)
            link.state = link.placed and "placed" or model.spare_links > 0 and "free" or ""
        end
        for _, spot in ipairs(model.spots) do
            local x, y = center(spot.q, spot.r)
            put(spot, x, y, SPOT)
            spot.addable = model.spare_sockets > 0
        end

        show_shapes(self, model)

        model.links_text = "LINKS " .. model.spare_links
        model.sockets_text = "SOCKETS " .. model.spare_sockets
        model.link_blocked, model.socket_blocked = model.scrap < model.link_price, model.scrap < model.socket_price
        model.buy_link_text = (model.link_blocked and "NEED " or "LINK ") .. model.link_price
        model.buy_socket_text = (model.socket_blocked and "NEED " or "SOCKET ") .. model.socket_price
        model.hold_state = self.over_hold and "ok" or ""

        -- the card of what is dragged, else of what the mouse is over; again when the board changed
        local shown = self.dragged or self.hover
        if shown ~= self.card_of or self.card_is_old then
            self.card_of, self.card_is_old = shown, false
            model.card = shown and run.reactor.card(shown) or nil
        end

        local recent = self.message and self.time - self.message_at < MESSAGE_SECONDS
        model.status = recent and self.message or HELP
        model.status_color = recent and "text-dim" or "label"
    end,

    draw_board = function(self, g)
        local model = self.model
        if not model.sockets then return end
        for _, shape in ipairs(model.shapes) do fill_shape(g, shape.corners, ui.fade(ui.color(shape.look), 0.25)) end
        for _, link in ipairs(model.links) do
            local x, y = center(link.q, link.r)
            local x2, y2 = center(link.q2, link.r2)
            local color = link.look or (link.placed and "text-dim") or (self.link_hover == link and "cyan-mid") or "slot-empty"
            g:line(x, y, x2, y2, link.look and 8 or link.placed and 4 or 2, color)
        end
    end,

    enter = function(self, event) if event.item.full then self.hover = event.item.relic end end,
    leave = function(self, event) if self.hover == event.item.relic then self.hover = nil end end,
    link_enter = function(self, event) self.link_hover = event.item end,
    link_leave = function(self, event) if self.link_hover == event.item then self.link_hover = nil end end,

    link = function(self, event)
        local link = event.item
        local was_placed = link.placed
        if not run.reactor.link(link.q, link.r, link.q2, link.r2) then
            say(self, self.model.shop_open and "No spare link. Buy one on the right." or "No spare link. The shop sells more.")
            return
        end
        self.card_is_old = true
        say(self, was_placed and "Took the link back." or "Linked.")
    end,

    add_socket = function(self, event)
        if run.reactor.add_socket(event.item.q, event.item.r) then say(self, "Added a socket.") end
    end,
    -- an empty socket the player added goes back with a click
    socket = function(self, event)
        local socket = event.item
        if socket.full or not socket.added then return end
        self.card_is_old = true
        say(self, run.reactor.remove_socket(socket.q, socket.r) and "Took the socket back." or "Other sockets hang on this one.")
    end,

    -- an origin, to see what its shapes do
    pick = function(self, event) self.picked = event.item.look end,

    -- a relic is dragged by its id
    drag = function(self, event)
        local slot = event.item
        if not slot or not slot.full then return nil end
        self.dragged = slot.relic
        return slot.relic, { image = slot.picture, border = "cyan", fill = slot.kind .. "-fill" }
    end,
    drag_over = function(self, event)
        self.over = { q = event.item.q, r = event.item.r }
        return true
    end,
    drag_exit = function(self, event)
        if self.over and self.over.q == event.item.q and self.over.r == event.item.r then self.over = nil end
    end,
    drop = function(self, event)
        run.reactor.place(event.payload, event.item.q, event.item.r)
        self.card_is_old = true
        return true
    end,
    hold_over = function(self) self.over_hold = true return true end,
    hold_exit = function(self) self.over_hold = nil end,
    hold_drop = function(self, event)
        run.reactor.take_out(event.payload)
        self.card_is_old = true
        return true
    end,
    drag_done = function(self) self.dragged, self.over, self.over_hold = nil, nil, nil end,

    buy_link = function() run.reactor.buy_link() end,
    buy_socket = function() run.reactor.buy_socket() end,
    close = function() run.reactor.show(false) end,
    key = function(self, name)
        if name ~= "Escape" then return false end
        run.reactor.show(false)
        return true
    end,
})
