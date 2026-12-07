game.event_handler:on_key_pressed(function(event)
    -- in the main scene Escape pauses instead (SceneMain handles that)
    if event.code == sf.Keyboard.Key.Escape then
        local scene = game.scene_manager.current_scene
        if scene ~= nil and scene.name == "pilot_select" then
            game.scene_manager:change_scene("main_menu")
        elseif scene == nil or scene.name ~= "main" then
            game:request_close()
        end
    end
end)

game.event_handler:on_player_died(function(event)
    log.info("player died")
end)
