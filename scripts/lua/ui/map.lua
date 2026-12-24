-- The map screen (assets/screens/map.xml): the whole map, moved by dragging and zoomed with the
-- wheel, the waypoints, and the map's options with the minimap as they make it. The run scene
-- writes what is on it into the model every frame (UI_SCREENS.md, A run's views), and
-- ui/parts/map_parts.lua draws it; waypoints are changed through Lua's `run.map`.

local map_parts = require("ui.parts.map_parts")
local option_rows = require("ui.parts.option_rows")
local OPTIONS = require("ui.parts.map_options")

local CLOSEST, FURTHEST = 0.4, 0.006 -- px a world px takes
local ZOOM_STEP = 1.25
local PAN_SPEED = 900                -- px a second, with the ship's keys
local HELP = "Drag to move, wheel to zoom, right-click to mark"
local OPTIONS_HELP = "Drag the minimap to where you want it"

local last_scale = 0.05 -- kept from one visit to the next
local last_tab = "waypoints"

local function clamp(value, low, high) return math.max(low, math.min(value, high)) end

-- what of space the canvas shows, as run.map.draw takes it
local function view_of(self)
    return { x = 0, y = 0, w = self.canvas.width, h = self.canvas.height, center_x = self.x, center_y = self.y,
             scale = self.scale, turn = 0, round = false }
end

-- zoomed by `factor`, what is under (x, y) staying there
local function zoom(self, factor, x, y)
    local view = view_of(self)
    x, y = x or view.w / 2, y or view.h / 2
    local world_x, world_y = map_parts.to_world(view, x, y)
    self.scale = clamp(self.scale * factor, FURTHEST, CLOSEST)
    last_scale = self.scale
    -- (following the ship, it stays in the middle)
    if self.follow then return end
    self.x = world_x - (x - view.w / 2) / self.scale
    self.y = world_y - (y - view.h / 2) / self.scale
end

local function look_at(self, place)
    self.x, self.y, self.follow = place.x, place.y, false
end

-- ---- the waypoint being edited ----

local function selected(self) return self.model.waypoints and self.model.waypoints[self.picked or 0] end

-- the name as it was typed, whether or not Enter was pressed after it
local function keep_name(self)
    local waypoint = selected(self)
    if not waypoint or self.name_field.text == waypoint.name then return end
    run.map.set(self.picked, { name = self.name_field.text })
    self.name_is_old = true
end

local function pick(self, index)
    keep_name(self)
    self.picked = index
    self.name_is_old = true
    if index then self.tab = "waypoints" end
end

local function add(self, x, y, name)
    local index = run.map.add({ x = x, y = y, name = name })
    if index then pick(self, index) else self.model.note = "The map has no room for more waypoints" end
end

-- ---- the options ----

local function show_options(self)
    self.model.rows = self.tab == "options" and option_rows.view(OPTIONS) or {}
end

local function set_tab(self, tab)
    if tab ~= "waypoints" then pick(self, nil) end
    self.tab, last_tab = tab, tab
    self.model.note = nil
    show_options(self)
end

local function close(self)
    keep_name(self)
    settings:save()
    run.map.show(false)
end

ui.controller("map", {
    initialize = function(self)
        self.scale, self.follow, self.x, self.y = last_scale, true, 0, 0
        self.tab = last_tab
        self.model.label_width, self.model.shown_width = 166, 58
        local input = controls.input("map")
        if input then self.close_key.text = controls.label(input) end
        show_options(self)
    end,

    update = function(self, seconds)
        local model = self.model
        if not model.ship then return end
        -- with the run standing still the ship's keys move the map
        if settings.map.pause then
            local function held(action) return controls.is_down(action) and 1 or 0 end
            local across, down = held("turn_right") - held("turn_left"), held("reverse") - held("thrust")
            if across ~= 0 or down ~= 0 then
                self.x = self.x + across * PAN_SPEED * seconds / self.scale
                self.y = self.y + down * PAN_SPEED * seconds / self.scale
                self.follow = false
            end
        end
        if self.follow then
            local middle = model.ship.present and model.ship or model.camera
            self.x, self.y = middle.x, middle.y
        end

        -- a waypoint that is gone isn't edited any more
        if self.picked and not selected(self) then self.picked = nil end
        local waypoint = selected(self)
        model.selected = self.picked
        model.editing = waypoint ~= nil
        if waypoint then
            if self.name_is_old then self.name_field.text, self.name_is_old = waypoint.name, false end
            model.edit_place = map_parts.place_text(model, waypoint.x, waypoint.y)
            model.edit_shown = waypoint.shown
            local colors = {}
            for i, color in ipairs(run.map.colors) do colors[i] = { color = color, state = color == waypoint.color and "picked" or "" } end
            model.colors = colors
        end
        for _, one in ipairs(model.waypoints) do
            one.distance = map_parts.distance_text(model, one)
            one.state = one.index == self.picked and "picked" or ""
            one.name_color = one.shown and "text" or "label"
        end
        model.no_waypoints = #model.waypoints == 0
        model.waypoints_tab, model.options_tab = self.tab == "waypoints", self.tab == "options"
        model.waypoints_style = model.waypoints_tab and "tab-active narrow" or "tab narrow"
        model.options_style = model.options_tab and "tab-active narrow" or "tab narrow"
        model.explored_text = string.format("%.0f SQ KM", model.explored * (model.chunk_size / 1000) ^ 2)
        model.help = model.note or (model.options_tab and settings.map.minimap and OPTIONS_HELP) or HELP
        model.followed = self.follow

        local mouse = self.mouse
        if mouse and self.over then
            local x, y = map_parts.to_world(view_of(self), mouse.x, mouse.y)
            model.mouse_place = map_parts.place_text(model, x, y)
        else
            model.mouse_place = map_parts.place_text(model, self.x, self.y)
        end
    end,

    draw = function(self, g, width, height)
        local model = self.model
        if not model.ship then return end
        model.view_w, model.view_h = width, height
        local view = view_of(self)
        map_parts.draw_map(g, model, view)
        map_parts.draw_scale(g, view, self.panel.x + self.panel.width + 24, height - 24)
        -- the minimap as the options make it, where it will be (or beside the panel)
        if self.tab == "options" and settings.map.minimap then
            model.loadout_right = self.panel.x + self.panel.width
            map_parts.draw_minimap(g, model, width, height)
        end
    end,

    -- ---- the mouse on the map ----
    enter = function(self) self.over = true end,
    leave = function(self) self.over = false end,

    press = function(self, event)
        self.mouse = { x = event.x, y = event.y }
        self.model.note = nil
        if self.tab == "options" and settings.map.minimap then
            local x, y, size = map_parts.minimap_box(self.model, self.canvas.width, self.canvas.height)
            if event.x >= x and event.y >= y and event.x < x + size and event.y < y + size then
                self.carry = { x = event.x - x, y = event.y - y } -- the minimap, held there
                return
            end
        end
        self.grab = { x = event.x, y = event.y, center_x = self.x, center_y = self.y }
    end,

    move = function(self, event)
        self.mouse = { x = event.x, y = event.y }
        if self.carry then
            map_parts.place_minimap(event.x - self.carry.x, event.y - self.carry.y, self.canvas.width, self.canvas.height)
            show_options(self)
            return
        end
        local grab = self.grab
        if not grab then return end
        local dx, dy = event.x - grab.x, event.y - grab.y
        if not grab.moved and dx * dx + dy * dy < 16 then return end
        grab.moved = true
        self.x, self.y, self.follow = grab.center_x - dx / self.scale, grab.center_y - dy / self.scale, false
    end,

    -- let go without having moved: a click, on a waypoint or beside them all
    release = function(self, event)
        local grab = self.grab
        self.grab, self.carry = nil, nil
        if not grab or grab.moved then return end
        local waypoint = map_parts.at(self.model, view_of(self), event.x, event.y)
        pick(self, waypoint and waypoint.index or nil)
    end,

    wheel = function(self, event) zoom(self, ZOOM_STEP ^ event.value, event.x, event.y) end,

    key = function(self, name)
        if name == "Escape" then
            if self.picked then pick(self, nil) else close(self) end
            return true
        elseif name == controls.input("map") then
            close(self)
            return true
        elseif name == controls.input("map_zoom_in") then
            zoom(self, ZOOM_STEP)
            return true
        elseif name == controls.input("map_zoom_out") then
            zoom(self, 1 / ZOOM_STEP)
            return true
        elseif name == "MouseRight" and self.over and self.mouse then
            -- on a waypoint: that one; on a landmark: one with its name; else a new one there
            local view = view_of(self)
            local waypoint, landmark = map_parts.at(self.model, view, self.mouse.x, self.mouse.y)
            if waypoint then
                pick(self, waypoint.index)
            elseif landmark then
                add(self, landmark.x, landmark.y, landmark.name)
            else
                local x, y = map_parts.to_world(view, self.mouse.x, self.mouse.y)
                add(self, x, y)
            end
            return true
        end
        return false
    end,

    -- ---- the panel ----
    show_waypoints = function(self) set_tab(self, "waypoints") end,
    show_options = function(self) set_tab(self, "options") end,
    follow_ship = function(self) self.follow = true end,
    close = close,

    -- a waypoint in the list: to it, and to change it
    go_to = function(self, event)
        look_at(self, event.item)
        pick(self, event.item.index)
    end,
    show_one = function(self, event) run.map.set(event.item.index, { shown = event.value }) end,
    add_here = function(self)
        local ship = self.model.ship
        if ship.present then add(self, ship.x, ship.y) end
    end,
    rename = keep_name,
    pick_color = function(self, event) run.map.set(self.picked, { color = event.item.color }) end,
    remove = function(self)
        run.map.remove(self.picked)
        self.picked = nil
    end,
    done = function(self) pick(self, nil) end,

    -- an option changed (option_rows.lua)
    set = function(self, event)
        local row = OPTIONS[event.item.index]
        if not row or not row.set then return end
        row.set(event.value)
        show_options(self)
    end,
    listen = function() end, -- none of them is a key
    defaults = function(self)
        settings:reset("map")
        show_options(self)
    end,
})
