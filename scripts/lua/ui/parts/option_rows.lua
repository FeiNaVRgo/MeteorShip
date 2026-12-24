-- Lists of options, as SETTINGS and the map screen show them: rows written as below, made ready
-- for assets/screens/option_rows.xml, which draws them.
--     local option_rows = require("ui.parts.option_rows")
--     model.rows = option_rows.view(ROWS)
--
-- A row is one of:
--   { heading = "EFFECTS" }
--   { toggle = "BLOOM", get = function() return true end, set = function(on) end }
--   { slider = "GLOW", min = 0, max = 2, step = 0.05, get = ..., set = ..., shown = function(v) return "100%" end }
--   { choice = "MODE", options = function() return { "A", "B" } end, get = function() return 1 end, set = function(i) end }
--   { key = "THRUST", action = "thrust" }                       -- a control (game/Ship/Controls.h)
--   { field = "RUN SEED", get = function() return "" end, set = function(text) return true end }
-- Any row may also have `tip` (its tooltip, a text or a function), `off` (a function: true
-- greys it out) and `shown` (what it is set to, at the row's right end).
--
-- The view that includes option_rows.xml has label_width and shown_width in its model, and in
-- its controller `set` (event.item.index is the row, event.value its new value) and `listen`
-- (a key's button).

local option_rows = {}

local KINDS = { "heading", "toggle", "slider", "choice", "key", "field" }

local function value_of(x) if type(x) == "function" then return x() end return x end

-- the view's row for a row of the list, with every kind's switch set (false, not nil, so the
-- bindings don't look in the model)
local function view_row(index, row, listening)
    local item = { index = index, control = row.heading == nil, off = row.off ~= nil and row.off() or false,
                   tip = value_of(row.tip) }
    for _, kind in ipairs(KINDS) do
        item[kind] = row[kind] ~= nil
        if row[kind] then item.label = row[kind] end
    end
    if row.toggle then
        item.on = row.get() == true
    elseif row.slider then
        local value = row.get()
        item.value, item.min, item.max, item.step = value, row.min or 0, row.max or 1, row.step or 0.05
        if row.shown then item.shown = row.shown(value) end
    elseif row.choice then
        item.options = row.options()
        item.picked = row.get()
    elseif row.key then
        local waiting = listening == row.action
        local input = controls.input(row.action)
        item.key_text = waiting and "PRESS A KEY OR BUTTON..." or (input and controls.label(input) or "-")
        item.key_style = waiting and "" or "secondary"
        item.action = row.action
    elseif row.field then
        item.text = row.get()
    end
    if row.shown and not row.slider then item.shown = row.shown() end
    return item
end

-- the rows for the model; `listening`: the action whose key is being picked, if one is
function option_rows.view(rows, listening)
    local list = {}
    for i, row in ipairs(rows) do list[i] = view_row(i, row, listening) end
    return list
end

return option_rows
