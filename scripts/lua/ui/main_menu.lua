-- The title screen (assets/screens/main_menu.xml). UI_SCREENS.md explains ui.screen.

ui.screen("main_menu", {
    actions = {
        -- a run starts with choosing a save file, a run slot and who flies
        play = function() game.scene_manager:change_scene("save_files") end,
        settings = function() game.scene_manager:change_scene("settings") end,
        -- closes after this frame, like Escape and the window's close button
        exit = function() game:request_close() end,
    },
})
