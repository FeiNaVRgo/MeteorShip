-- PAUSED (assets/screens/pause.xml): the buttons ask the run (Lua's `run`).

ui.controller("pause", {
    resume = function() run.resume() end,
    restart = function() run.restart() end,
    main_menu = function() run.main_menu() end,
})
