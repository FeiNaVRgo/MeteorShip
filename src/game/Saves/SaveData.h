#ifndef METEORSHIP_SAVEDATA_H
#define METEORSHIP_SAVEDATA_H

// What the save files hold, as plain structs written and read field by field
// (engine/Saves/Serialization.h): the JSON keys are the member names. Each file is
// versioned (engine/Saves/SaveFile.h; game/Saves/Migrations.h has the versions). A field
// missing from a file keeps its default here, so older files still load after fields are
// added.
//
//   <save dir>/saves/profile_<1..5>/profile.json   a save file: ProfileData
//   <save dir>/saves/profile_<1..5>/run_<1..3>.json a run in progress: RunSave

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <boost/json.hpp>

#include "engine/Spatial/ChunkRecord.h"

namespace ms::saves {
    inline constexpr int ProfileCount = 5;
    inline constexpr int SlotCount = 3;

    // A run slot as its card shows it, kept in the profile so the card needs no run file.
    struct SlotSummary {
        std::string pilot;     // the pilot's id
        std::string pilotName; // as it was called then
        int wave = 0;          // waves cleared
        int score = 0;
        float time = 0.f;      // seconds survived
        std::string savedAt;   // "2026-12-07 15:40", local time
    };

    // A run that ended, as the save file's record (Stats.h) remembers it.
    struct RunRecord {
        std::string pilot;     // the pilot's id
        std::string pilotName; // as it was called then
        int wave = 0;          // the wave it ended in
        int score = 0;
        int kills = 0;
        float time = 0.f;      // seconds survived
        int scrap = 0;         // collected
        std::string lostTo;    // what destroyed the ship: an enemy's id, a body's kind, "unknown"
        std::string endedAt;   // "2026-12-09 21:40", local time
    };

    // A save file: who it is, how it has gone so far, and its runs in progress.
    struct ProfileData {
        std::string name;
        std::string created;
        std::string lastPlayed;
        float playTime = 0.f; // seconds in runs
        int bestScore = 0;
        int bestWave = 0;
        int runsStarted = 0;
        int runsLost = 0;
        // what has happened over every run, by name ("kills.<enemy>", "killed_by.<cause>",
        // "scrap_collected"...; Stats.h lists them); Lua reads and adds to them (SaveFile)
        std::map<std::string, int> counters;
        // the last runs that ended, oldest first (at most HistoryLength, Stats.h)
        std::vector<RunRecord> history;
        // pilots, turrets and spells this save has unlocked, and seen, by kind
        std::map<std::string, std::vector<std::string>> unlocked;
        std::map<std::string, std::vector<std::string>> discovered;
        // one per run slot; nullopt for an empty one
        std::vector<std::optional<SlotSummary>> slots = std::vector<std::optional<SlotSummary>>(SlotCount);
    };

    // ---- a run in progress ----

    struct SpellSave {
        std::string id;
        std::optional<int> uses; // casts left, for a spell with limited uses
    };

    struct TurretSave {
        std::string id;
        std::vector<std::optional<SpellSave>> spells; // its slots, in deck order
        bool manual = false;                          // aims at the mouse instead of by itself
        std::optional<float> mana;
    };

    // a spell or a turret, lying in space or in a slot
    struct ItemSave {
        std::optional<SpellSave> spell;
        std::optional<TurretSave> turret;
    };

    // the ship's spell slots and turret mounts, in order
    struct InventorySave {
        std::vector<std::optional<SpellSave>> spells;
        std::vector<std::optional<TurretSave>> turrets;
    };

    // A run in progress. What it is made from comes first, read before the rest: who
    // flies, the seed and the chunk it started in. The ship and the world go on top of
    // what those make, and the rest of the run's state is its parts.
    struct RunSave {
        SlotSummary summary;
        std::string pilot;
        std::uint64_t seed = 0;
        engine::spatial::ChunkCoord origin; // the chunk the run started in
        // the ship's saved components (engine/Saves/SavedEntity.h, saveComponents):
        // where it is, its hull, its pilot's stats and its abilities' time left
        boost::json::object ship;
        // everything else, by name (SceneMain::listRunParts): stats, scrap, waves, the
        // shop, the inventory, the random stream (engine/Saves/Parts.h)
        boost::json::object parts;
        // every chunk filled so far, with everything in it that can be made again
        // (engine/Saves/SavedEntity.h)
        std::vector<engine::spatial::ChunkRecord> chunks;
    };
}

#endif //METEORSHIP_SAVEDATA_H
