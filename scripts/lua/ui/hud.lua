-- The HUD's controller (assets/screens/hud.xml). Every frame the game writes its readings
-- into self.model (UI_SCREENS.md lists them) and then update runs: it turns them into what
-- the view shows (texts, colours, where the wave readout goes).

local MARGIN, STATUS_WIDTH = 16, 240

local function round(x) return math.floor(x + 0.5) end

-- a turret's tile: manual aim is bright, automatic dim
local TURRET = {
    manual = { frame = "cyan", tag = "M", tag_fill = "cyan", tag_color = "ink" },
    auto = { frame = "cyan-mid", tag = "A", tag_fill = "background", tag_color = "label" },
}

-- a control's key as the HUD shows it ("TAB"), from Settings -> KEYBINDS
local function key_of(action, fallback)
    local input = controls and controls.input(action)
    return input and controls.label(input) or fallback
end

ui.controller("hud", {
    initialize = function(self) self.loadout_key.text = key_of("loadout", "TAB") end,
    update = function(self)
        local model = self.model
        if model.turrets == nil then return end -- no readings yet

        for _, turret in ipairs(model.turrets) do
            if turret.mounted then
                local look = turret.manual and TURRET.manual or TURRET.auto
                turret.frame, turret.tag, turret.tag_fill, turret.tag_color = look.frame, look.tag, look.tag_fill, look.tag_color
            end
        end

        -- top centre: between the loadout panel and the status column while the loadout is open
        local centre = round(model.screen_w / 2)
        if model.loadout_open and model.loadout_right > 0 then
            centre = round((model.loadout_right + model.screen_w - MARGIN - STATUS_WIDTH) / 2)
        end
        model.wave_shift = centre - model.screen_w / 2
        model.wave_text = model.wave > 0 and tostring(model.wave) or "-"
        -- texts are only made again when what they show changes (less for Lua to collect)
        local seconds = math.floor(model.time)
        if seconds ~= self.seconds then
            self.seconds = seconds
            model.clock = string.format("%d:%02d", seconds // 60, seconds % 60)
        end
        if model.wave_note ~= self.wave_note then
            self.wave_note = model.wave_note
            model.wave_note_text = model.wave_note and model.wave_note:upper()
        end

        -- top right: the hull goes amber at half and red at a quarter
        local hull = model.hull
        model.hull_now = math.ceil(math.max(0, hull.current))
        model.hull_max = math.ceil(hull.max)
        model.hull_color = hull.fraction <= 0.25 and "worse" or hull.fraction <= 0.5 and "warn" or "text"
        for _, ability in ipairs(model.abilities) do
            if ability.active > 0 then
                ability.status, ability.status_color, ability.status_halo = string.format("ON %.1fS", ability.active), "warn", false
            elseif ability.remaining <= 0 then
                ability.status, ability.status_color, ability.status_halo = "READY", "cyan", true
            else
                ability.status, ability.status_color, ability.status_halo = string.format("%.1fS", ability.remaining), "label", false
            end
            ability.bar_color = ability.remaining <= 0 and "cyan" or "cyan-mid"
        end
        if model.totals == nil then
            model.totals = {
                { name = "SCORE", color = "text" },
                { name = "SCRAP", color = "cyan" },
                { name = "KILLS", color = "text" },
                { name = "BEST", color = "text-dim" },
            }
        end
        local totals = model.totals
        totals[1].value, totals[2].value, totals[3].value, totals[4].value = model.score, model.scrap, model.kills, model.best

        -- bottom centre: the loadout panel covers it while it is open
        model.show_message = model.message ~= nil and not model.loadout_open
    end,
})
