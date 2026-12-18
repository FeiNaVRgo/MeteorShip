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

namespace ms::saves {
    inline constexpr int ProfileCount = 5;
    inline constexpr int SlotCount = 3;

    struct Vec2 {
        float x = 0.f;
        float y = 0.f;
    };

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

    // an EntityRecipe (engine/Spatial/ChunkStore.h)
    struct EntitySave {
        int kind = 0;          // world::RecipeKind (game/World/ChunkContent.h)
        std::string id;
        int value = 0;
        Vec2 position;
        float rotation = 0.f;
        Vec2 velocity;
        float health = 0.f;
        float spin = 0.f;
        float scale = 1.f;
        std::uint64_t seed = 0;
        std::optional<float> life; // seconds until it vanishes; none: it stays
        std::optional<ItemSave> item;
    };

    struct ChunkSaveData {
        int x = 0;
        int y = 0;
        std::string generator;
        std::vector<EntitySave> entities;
    };

    struct AbilitySave {
        std::string name;
        float remaining = 0.f; // until it can be used again
        float active = 0.f;    // until its on_end
    };

    struct ShipSave {
        Vec2 position;
        float rotation = 0.f;
        Vec2 velocity;
        float health = 0.f;
        float invulnerable = 0.f;
        // pilots::PilotStats as they were (an ability running may have changed them;
        // its on_end runs when `active` runs out again)
        float damage = 1.f;
        float fireRate = 1.f;
        float manaRecharge = 1.f;
        float scrapGain = 1.f;
        std::vector<AbilitySave> abilities;
    };

    struct ShopOfferSave {
        bool turret = false;
        std::string id;
        bool sold = false;
    };

    struct RunSave {
        SlotSummary summary;
        std::string pilot;
        std::uint64_t seed = 0;
        std::string random; // the run's random stream, as std::mt19937_64 writes it
        int originX = 0;    // the chunk the run started in
        int originY = 0;

        int score = 0;
        int kills = 0;
        float time = 0.f;
        int scrap = 0;
        float scrapFraction = 0.f;
        // this run's counters, by the save file's names (Stats.h): its report at the end
        std::map<std::string, int> counters;

        // the wave director between waves (WaveDirector::Progress)
        std::uint64_t waveIndex = 0;
        int loop = 0;
        int wavesStarted = 0;
        float pauseLeft = 0.f;

        bool shopOpen = false;
        int shopWave = 0;
        int shopRerolls = 0;
        std::vector<ShopOfferSave> shopOffers;

        ShipSave ship;
        std::vector<std::optional<SpellSave>> spells;   // the spell slots
        std::vector<std::optional<TurretSave>> turrets; // the turret mounts
        std::vector<ChunkSaveData> chunks;              // every chunk filled so far
    };
}

#endif //METEORSHIP_SAVEDATA_H
