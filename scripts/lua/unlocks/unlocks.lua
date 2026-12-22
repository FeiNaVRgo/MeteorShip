-- Unlock rules (CUSTOM_ENTITIES.md, Unlocks). A pilot, turret, spell or relic with a "locked" hint
-- (in its pilots.define, or its JSON file) stays out of a save file's runs until its rule
-- here says it has been earned: never dropped, never sold, a pilot not flown. The game
-- runs the rules of what a save file hasn't unlocked yet when a run starts, when the
-- ship kills an enemy, when a wave starts or is cleared, when a run is lost, and when
-- the pilot select or collection screen opens. Keep each rule in step with its hint.
--
-- Don't lock what a starting kit holds (a pilot's loadout, a "starting" item, or the spells
-- in such a turret): kits are given whatever their locks.
--
-- A rule gets the save file (SaveFile): best_score, best_wave (most waves cleared in one
-- run), runs_started, runs_lost, play_time, and save:counter(name) for any of the game's
-- counters (src/game/SceneLogic/Saves/Stats.h: "kills", "kills.<enemy>", "killed_by.<cause>",
-- "waves_cleared", "deaths", "scrap_collected", "distance"...) or one a script keeps with
-- save:add(name). Any script can also call
-- game.profile:unlock(kind, id) itself, from a boss's on_death for instance.

-- pilots
unlocks.rule("pilot", "vex", function(save) return save.best_wave >= 5 end)
unlocks.rule("pilot", "bastion", function(save) return save:counter("kills.gunship") >= 3 end)

-- spells
unlocks.rule("spell", "phase_step", function(save) return save:counter("kills.dreadnought") >= 1 end)
unlocks.rule("spell", "seeker_missile", function(save) return save:counter("kills.gunship") >= 10 end)
unlocks.rule("spell", "leech_charm", function(save) return save.best_wave >= 8 end)
unlocks.rule("spell", "add_expiration_trigger", function(save) return save:counter("waves_cleared") >= 20 end)

-- turrets
unlocks.rule("turret", "sweeper", function(save) return save.best_wave >= 10 end)
unlocks.rule("turret", "launcher", function(save) return save:counter("kills") >= 100 end)
