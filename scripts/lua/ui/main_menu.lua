-- The title screen's controller (assets/screens/main_menu.xml). UI_SCREENS.md explains
-- ui.controller: each onAction="#name" in the view calls the function of that name.

ui.controller("main_menu", {
    -- a run starts with choosing a save file, a run slot and who flies
    play = function() game.scene_manager:change_scene("save_files") end,
    settings = function() game.scene_manager:change_scene("settings") end,
    -- closes after this frame, like Escape and the window's close button
    exit = function() game:request_close() end,
})
