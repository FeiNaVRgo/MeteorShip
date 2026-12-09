-- Steam achievements (CUSTOM_ENTITIES.md, Achievements). Each name is an achievement's API
-- name, set up on the Steamworks site with its title, description and icons; a name Steam
-- doesn't know is ignored. The game checks the rules of what the player doesn't have yet
-- whenever it checks unlocks (run start, kills, waves, a lost run), against the save file
-- being played. Without Steam no rule runs.
--
-- A rule gets the save file (SaveFile), like an unlock rule: best_score, best_wave,
-- runs_started, runs_lost, play_time, save:counter(name) and save:has_unlocked(kind, id).
-- The counters are listed in src/game/SceneLogic/Saves/Stats.h ("kills.<enemy>",
-- "killed_by.<cause>", "destroyed.<body>", "scrap_collected", "distance"...).
--
-- Anything else can unlock one itself with steam.unlock(name), a boss's on_death for instance.

local function sum(save, ...)
    local total = 0
    for _, name in ipairs({ ... }) do total = total + save:counter(name) end
    return total
end

-- killing
achievements.define("FIRST_BLOOD", function(save) return save:counter("kills") >= 1 end)
achievements.define("KILLS_100", function(save) return save:counter("kills") >= 100 end)
achievements.define("KILLS_1000", function(save) return save:counter("kills") >= 1000 end)
achievements.define("GUNSHIP_HUNTER", function(save) return save:counter("kills.gunship") >= 25 end)
achievements.define("DREADNOUGHT_DOWN", function(save) return save:counter("kills.dreadnought") >= 1 end)

-- lasting
achievements.define("WAVE_5", function(save) return save.best_wave >= 5 end)
achievements.define("WAVE_10", function(save) return save.best_wave >= 10 end)
achievements.define("WAVE_20", function(save) return save.best_wave >= 20 end)
achievements.define("HALF_AN_HOUR", function(save) return save:counter("longest_run") >= 30 * 60 end)

-- getting by
achievements.define("SCRAPPER", function(save) return save:counter("scrap_collected") >= 1000 end)
achievements.define("ROCK_BREAKER", function(save) return sum(save, "destroyed.asteroid", "destroyed.ore_asteroid") >= 100 end)
achievements.define("FULL_ROSTER", function(save)
    return save:has_unlocked("pilot", "vex") and save:has_unlocked("pilot", "bastion")
end)

-- losing
achievements.define("TEN_MARKS", function(save) return save:counter("deaths") >= 10 end)
achievements.define("EVENT_HORIZON", function(save)
    return sum(save, "killed_by.black_hole", "killed_by.quasar", "killed_by.starved_hole") >= 1
end)
