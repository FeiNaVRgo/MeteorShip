#ifndef METEORSHIP_RUNSAVER_H
#define METEORSHIP_RUNSAVER_H

// A whole run as its run file holds it (saves::RunSave), and back: who flies it, the ship's
// saved components, the world chunk by chunk, and the rest of the run's state as named parts.
// Where it is written is RunSaveFile's.

#include <string>

#include "engine/Saves/Parts.h"
#include "game/Run/CurrentRun.h"
#include "game/Saves/SaveData.h"

namespace ms::engine {
    class World;
}

namespace ms::content {
    class Catalog;
}

namespace ms::run {
    class Shop;
    class WaveSpawner;

    class RunSaver {
        engine::World& world;
        CurrentRun& run;
        inventory::Inventory& inventory;
        WaveSpawner& waves;
        Shop& shop;
        const content::Catalog& catalog;
        engine::saves::Parts parts;

        // The run's state that isn't an entity, saved under these names as it is
        // (RunSave::parts). To save something new about the run, keep it in CurrentRun (a
        // plain struct, number, map...) and add a line here.
        void listParts();

    public:
        // what it is given must outlive it
        RunSaver(engine::World& world, CurrentRun& run, inventory::Inventory& inventory, WaveSpawner& waves, Shop& shop,
                 const content::Catalog& catalog);
        RunSaver(const RunSaver&) = delete; // its parts point at it
        RunSaver& operator=(const RunSaver&) = delete;

        // everything about the run as it is now; pilotName: the pilot's, for the slot's card
        [[nodiscard]] saves::RunSave capture(std::string pilotName);
        // Carries on with a saved run in a freshly cleared world where its ship has just been
        // made: the chunks, the parts, then the ship with its items and its saved components.
        void restore(const saves::RunSave& saved);
    };
}

#endif //METEORSHIP_RUNSAVER_H
