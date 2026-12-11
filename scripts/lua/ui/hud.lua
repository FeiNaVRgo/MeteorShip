-- The HUD over a run (assets/screens/hud.xml). Every frame the game writes its readings
-- into screen.data (UI_SCREENS.md lists them) and then update runs: it turns them into
-- what the layout shows (texts, colours, where the wave readout goes).

local MARGIN, STATUS_WIDTH = 16, 240

local function round(x) return math.floor(x + 0.5) end

-- a turret's tile: manual aim is bright, automatic dim
local TURRET = {
    manual = { frame = "cyan", tag = "M", tag_fill = "cyan", tag_color = "ink" },
    auto = { frame = "cyan-mid", tag = "A", tag_fill = "background", tag_color = "label" },
}

ui.screen("hud", {
    update = function(screen)
        local d = screen.data

        -- top left: a tile per mount, the box at least as wide as its header
        local mounts = #d.turrets
        d.turret_box_w = math.max(mounts * 48 + math.max(mounts - 1, 0) * 8, 216) + 16
        d.turret_rule_w = d.turret_box_w - 16
        for _, turret in ipairs(d.turrets) do
            if turret.mounted then
                local look = turret.manual and TURRET.manual or TURRET.auto
                turret.frame, turret.tag, turret.tag_fill, turret.tag_color = look.frame, look.tag, look.tag_fill, look.tag_color
            end
        end
        -- texts are only made again when what they show changes (less for Lua to collect)
        local backpack = d.backpack
        if backpack.carried ~= screen.carried or backpack.slots ~= screen.slots then
            screen.carried, screen.slots = backpack.carried, backpack.slots
            d.backpack_text = backpack.carried .. "/" .. backpack.slots
        end

        -- top centre: between the loadout panel and the status column while the loadout is open
        if d.loadout_open and d.loadout_right > 0 then
            d.wave_x = round((d.loadout_right + d.screen_w - MARGIN - STATUS_WIDTH) / 2)
        else
            d.wave_x = round(d.screen_w / 2)
        end
        d.wave_text = d.wave > 0 and tostring(d.wave) or "-"
        local seconds = math.floor(d.time)
        if seconds ~= screen.seconds then
            screen.seconds = seconds
            d.clock = string.format("%d:%02d", seconds // 60, seconds % 60)
        end
        if d.wave_note ~= screen.wave_note then
            screen.wave_note = d.wave_note
            d.wave_note_text = d.wave_note and d.wave_note:upper()
        end

        -- top right: the hull goes amber at half and red at a quarter
        local hull = d.hull
        d.hull_now = math.ceil(math.max(0, hull.current))
        d.hull_max = math.ceil(hull.max)
        d.hull_color = hull.fraction <= 0.25 and "worse" or hull.fraction <= 0.5 and "warn" or "text"
        for _, ability in ipairs(d.abilities) do
            if ability.active > 0 then
                ability.status, ability.status_color, ability.status_halo = string.format("ON %.1fS", ability.active), "warn", false
            elseif ability.remaining <= 0 then
                ability.status, ability.status_color, ability.status_halo = "READY", "cyan", true
            else
                ability.status, ability.status_color, ability.status_halo = string.format("%.1fS", ability.remaining), "label", false
            end
            ability.bar_color = ability.remaining <= 0 and "cyan" or "cyan-mid"
        end
        if d.totals == nil then
            d.totals = {
                { name = "SCORE", color = "text" },
                { name = "SCRAP", color = "cyan" },
                { name = "KILLS", color = "text" },
                { name = "BEST", color = "text-dim" },
            }
        end
        d.totals[1].value, d.totals[2].value, d.totals[3].value, d.totals[4].value = d.score, d.scrap, d.kills, d.best

        -- bottom centre: the loadout panel covers it while it is open
        d.show_message = d.message ~= nil and not d.loadout_open
    end,
})
