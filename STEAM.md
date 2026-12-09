# Steam

MeteorShip runs with Steam when Steam is there, and without it otherwise: the same build
works on Steam, on itch, or straight out of the build folder. Nothing of Steam is needed to
build. The code is `src/engine/Platform/Steam.h` (the Steamworks flat C API, loaded at
runtime), the Lua side is the `steam` table and `scripts/lua/achievements/` (CUSTOM_ENTITIES.md,
Steam), and `game.log` says what happened (`Steam: running as ...` or why not).

## What it does

- **Achievements**: Lua rules (`achievements.define(name, check)`) checked against the save
  file being played; `steam.unlock(name)` from any script.
- **Stats**: `steam.set_stat` / `get_stat` / `add_stat` from Lua, sent to Steam every few
  seconds and when the game closes.
- **Rich presence**: `steam.presence("status", ...)`, set from `scripts/lua/main.lua`.
- **Overlay**: Shift+Tab pauses a run. Steam starts before the window opens, so the overlay
  can hook into OpenGL.

## Trying it while developing

1. Get the Steamworks SDK (partner.steamgames.com, Downloads) and copy the library for your
   platform next to the game's executable:
   `sdk/redistributable_bin/linux64/libsteam_api.so`,
   `sdk/redistributable_bin/win64/steam_api64.dll` or
   `sdk/redistributable_bin/osx/libsteam_api.dylib`.
2. Put a `steam_appid.txt` holding the app id in the folder the game runs from (the working
   directory). Without an app id of your own, `480` is Valve's test game, Spacewar (Steam
   then shows you playing Spacewar, and its achievements aren't yours).
3. Start Steam, then the game. `METEORSHIP_NO_STEAM=1` turns Steam off for a run.

## Shipping on Steam

1. Configure with the game's app id: `cmake -DMETEORSHIP_STEAM_APP_ID=<id> ...`. Only
   `main.cpp` and `Game.cpp` rebuild. With an id, a game started outside Steam asks Steam to
   start it and quits (`SteamAPI_RestartAppIfNecessary`), so don't ship a `steam_appid.txt`.
2. Ship the Steamworks library next to the executable (step 1 above).
3. On the Steamworks site, add the achievements with the API names
   `scripts/lua/achievements/achievements.lua` uses (FIRST_BLOOD, KILLS_100, KILLS_1000,
   GUNSHIP_HUNTER, DREADNOUGHT_DOWN, WAVE_5, WAVE_10, WAVE_20, HALF_AN_HOUR, SCRAPPER,
   ROCK_BREAKER, FULL_ROSTER, TEN_MARKS, EVENT_HORIZON), each with its title, text and
   icons, and any stats scripts set.
4. **Steam Cloud** needs no code: in Steam Auto-Cloud, add the save folder, `MeteorShip/saves`
   under each platform's root, pattern `*`, recursive:
   Linux `LinuxXdgDataHome` (`~/.local/share`), Windows `WinAppDataLocal` (`%LOCALAPPDATA%`),
   macOS `MacAppSupport` (`~/Library/Application Support`). Leave `settings`, `logs` and
   `backups` out.
