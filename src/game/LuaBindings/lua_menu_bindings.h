#ifndef METEORSHIP_LUA_MENU_BINDINGS_H
#define METEORSHIP_LUA_MENU_BINDINGS_H

// What the menus' controllers read and change (UI_SCREENS.md, The menus' Lua). Save files
// and run slots count from 1, like their files.
//
//   saves.count, saves.slots          how many save files there are, and run slots in each
//   saves.reload()                    reads the save files again
//   saves.file(i)                     nil, or { name, created, best_score, best_wave, runs_started,
//                                     runs_lost, play_time, runs (filled slots) }
//   saves.create(i), saves.erase(i)   a new save file there / it moved into the backups folder
//   saves.select(i), saves.selected() the save file the menus are in (nil for none)
//   saves.rename(i, name)
//   saves.run(i, slot)                nil, or { pilot, pilot_name, saved_at, wave, score, time }
//   saves.abandon(i, slot)            the run given up (counted) and its slot emptied
//   saves.record(i)                   nil, or the save file's record (StatIcons.h, recordTable)
//   pilots.cards(i)                   every pilot's card, locked or not in save file i (nil: all
//                                     unlocked); its unlock rules run first
//   collection.list(i)                { pilots, turrets, spells }: what save file i has unlocked and found

#include <sol/forward.hpp>

namespace ms {
    class Game;
}

namespace ms::scripting {
    void lua_menu_bind(sol::state& lua, Game& game);
}

#endif //METEORSHIP_LUA_MENU_BINDINGS_H
