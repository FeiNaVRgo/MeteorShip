game.event_handler:on_key_pressed(function(event)
    -- in the main scene Escape pauses instead (SceneMain handles that)
    if event.code == sf.Keyboard.Key.Escape then
        local scene = game.scene_manager.current_scene
        if scene == nil or scene.name ~= "main" then
            game:request_close()
        end
    end

    -- TEMPORARY debug keys for testing the Phase 3 fixes; remove when done.
    -- F10: deal 1000 damage to the player (tests player death).
    if event.code == sf.Keyboard.Key.F10 then
        local world = game.world
        if world ~= nil then
            local ecs = world.ecs
            ecs:for_each_player(function(entity)
                if ecs:has_health(entity) then
                    ecs:get_health(entity):apply_damage(1000)
                end
            end)
        end
    end
    -- F11: leave and re-enter the main scene five times, then log the entity count
    -- (tests that the scene starts clean every run).
    if event.code == sf.Keyboard.Key.F11 then
        local scenes = game.scene_manager
        for _ = 1, 5 do
            scenes:change_scene("main_menu")
            scenes:change_scene("main")
        end
        log.info("entities alive after 5 scene restarts: " .. tostring(game.world.ecs:alive_count()))
    end
end)

game.event_handler:on_player_died(function(event)
    log.info("player died")
end)
