-- A save file's run slots (assets/screens/run_slots.xml). NEW RUN goes on to choosing a
-- pilot; CONTINUE carries on with the run kept there; ABANDON asks first, then gives the
-- run up (it counts as abandoned). The save file's name can be typed over.

local function play_time(seconds)
    local minutes = math.floor(seconds / 60)
    if minutes >= 60 then return string.format("%dh %02dm", minutes // 60, minutes % 60) end
    return minutes .. "m"
end

local function clock(seconds)
    seconds = math.floor(seconds)
    return string.format("%d:%02d", seconds // 60, seconds % 60)
end

local function refresh(self)
    local index = saves.selected()
    local file = index and saves.file(index)
    if not file then return end
    local model = self.model
    model.name = file.name
    model.summary = string.format("Best score %d  \u{b7}  best wave %d  \u{b7}  %d runs started, %d lost  \u{b7}  %s played",
        file.best_score, file.best_wave, file.runs_started, file.runs_lost, play_time(file.play_time))
    local slots = {}
    for slot = 1, saves.slots do
        local run = saves.run(index, slot)
        local row = { slot = slot, number = tostring(slot), number_style = run and "filled" or "" }
        if not run then
            row.state, row.title, row.detail = "empty", "Empty", "Start a new run here."
        elseif self.confirming == slot then
            row.state, row.title, row.detail = "confirm", "Abandon this run for good?", run.pilot_name
        else
            row.state, row.title, row.saved = "file", run.pilot_name, "saved " .. run.saved_at
            row.detail = string.format("Wave %d  \u{b7}  score %d  \u{b7}  %s", run.wave, run.score, clock(run.time))
            row.pilot = run.pilot
        end
        row.empty, row.confirming, row.filled = row.state == "empty", row.state == "confirm", row.state == "file"
        slots[#slots + 1] = row
    end
    model.slots = slots
end

ui.controller("run_slots", {
    initialize = function(self)
        -- nothing chosen on the list: the save file the last run was in, if any
        if not saves.selected() then saves.select(game.run_setup.profile) end
        refresh(self)
    end,
    update = function(self)
        -- nothing opened (or it went away): back to the list
        local index = saves.selected()
        if not (index and saves.file(index)) then game.scene_manager:change_scene("save_files") end
    end,
    -- the button, or Enter in the name
    rename = function(self)
        saves.rename(saves.selected(), self.name_field.text)
        refresh(self)
    end,
    new_run = function(self, event)
        local setup = game.run_setup
        setup.profile, setup.slot, setup.resume = saves.selected(), event.item.slot, false
        game.scene_manager:change_scene("pilot_select")
    end,
    continue_run = function(self, event)
        local setup = game.run_setup
        setup.pilot, setup.profile, setup.slot, setup.resume = event.item.pilot, saves.selected(), event.item.slot, true
        game.scene_manager:change_scene("main")
    end,
    abandon = function(self, event)
        self.confirming = event.item.slot
        refresh(self)
    end,
    confirm = function(self, event)
        saves.abandon(saves.selected(), event.item.slot)
        self.confirming = nil
        refresh(self)
    end,
    cancel = function(self)
        self.confirming = nil
        refresh(self)
    end,
    collection = function() game.scene_manager:change_scene("collection") end,
    record = function() game.scene_manager:change_scene("record") end,
    back = function() game.scene_manager:change_scene("save_files") end,
})
