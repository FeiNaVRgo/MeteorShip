game.event_handler:on_key_pressed(function(event)
    -- in the main scene Escape pauses instead (SceneMain handles that)
    if event.code == sf.Keyboard.Key.Escape then
        -- the run menus go back a step; the rest close the game
        local back = { pilot_select = "run_slots", collection = "run_slots", run_slots = "save_files", save_files = "main_menu" }
        local scene = game.scene_manager.current_scene
        if scene ~= nil and back[scene.name] then
            game.scene_manager:change_scene(back[scene.name])
        elseif scene == nil or scene.name ~= "main" then
            game:request_close()
        end
    end
end)

game.event_handler:on_player_died(function(event)
    log.info("player died")
end)
