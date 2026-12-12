-- SAVE FILES (assets/screens/save_files.xml): opening one goes on to its run slots; NEW
-- makes one and opens it; DELETE asks first, then moves it into the backups folder.

local function play_time(seconds)
    local minutes = math.floor(seconds / 60)
    if minutes >= 60 then return string.format("%dh %02dm", minutes // 60, minutes % 60) end
    return minutes .. "m"
end

-- the rows, from the save files as they are now
local function refresh(self)
    local files = {}
    for i = 1, saves.count do
        local file = saves.file(i)
        local row = { index = i, number = tostring(i), number_style = file and "filled" or "" }
        if not file then
            row.state, row.title, row.detail = "empty", "Empty", "Start a new save file here."
        elseif self.confirming == i then
            row.state, row.title, row.detail = "confirm", "Delete " .. file.name .. " and its runs?", "It goes to the backups folder."
        else
            row.state, row.title = "file", file.name
            row.detail = string.format("Best %d  \u{b7}  %s played  \u{b7}  %d/%d runs", file.best_score, play_time(file.play_time),
                file.runs, saves.slots)
        end
        row.empty, row.confirming, row.filled = row.state == "empty", row.state == "confirm", row.state == "file"
        files[#files + 1] = row
    end
    self.model.files = files
end

local function open(index)
    saves.select(index)
    game.scene_manager:change_scene("run_slots")
end

ui.controller("save_files", {
    initialize = function(self)
        saves.reload()
        refresh(self)
    end,
    open = function(self, event) open(event.item.index) end,
    create = function(self, event)
        saves.create(event.item.index)
        open(event.item.index)
    end,
    delete = function(self, event)
        self.confirming = event.item.index
        refresh(self)
    end,
    confirm = function(self, event)
        saves.erase(event.item.index)
        self.confirming = nil
        refresh(self)
    end,
    cancel = function(self)
        self.confirming = nil
        refresh(self)
    end,
    back = function() game.scene_manager:change_scene("main_menu") end,
})
