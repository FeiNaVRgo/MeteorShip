-- Listeners hear only the keys nothing else took: a view's key(self, name) that returns
-- true (the collection, the settings, the record) and the main scene's own (pause) keep
-- Escape for themselves.
game.event_handler:on_key_pressed(function(event)
    if event.code == sf.Keyboard.Key.Escape then
        -- the run menus go back a step; the rest close the game
        local back = { pilot_select = "run_slots", run_slots = "save_files", save_files = "main_menu" }
        local scene = game.scene_manager.current_scene
        if scene ~= nil and back[scene.name] then
            game.scene_manager:change_scene(back[scene.name])
        else
            game:request_close()
        end
    end
end)

game.event_handler:on_player_died(function(event)
    log.info("player died")
end)

-- What Steam friends see in their friends list (nothing happens without Steam). The game
-- sets nothing itself; change the words here.
local function pilot_name()
    local pilot = pilots.kinds[game.run_setup.pilot]
    return pilot and pilot.name or "a pilot"
end
steam.presence("status", "In the menus")
game.event_handler:on_wave_started(function(event)
    steam.presence("status", "Wave " .. event.wave .. ", flying " .. pilot_name())
end)
game.event_handler:on_player_died(function(event)
    steam.presence("status", "Lost a ship")
end)
