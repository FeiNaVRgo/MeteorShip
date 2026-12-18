#ifndef METEORSHIP_RUNSTATE_H
#define METEORSHIP_RUNSTATE_H

// Turning what a run has into save data and back (SaveData.h): spells and turrets by
// their definition id (with the uses, slots and mana that change during a run). The world's
// entities are saved as chunk records (engine/Spatial/ChunkMap.h, exportChunks).

#include <optional>
#include <string>
#include <vector>

#include "game/Inventory/Inventory.h"
#include "game/Saves/SaveData.h"

namespace ms::content {
    class Catalog;
}

namespace ms::saves {
    [[nodiscard]] SpellSave saveSpell(const inventory::Spell& spell);
    [[nodiscard]] TurretSave saveTurret(const inventory::Turret& turret);
    // The catalog's spell or turret with the saved uses (or slots, aim and mana); nullopt,
    // logged once, for an id the catalog doesn't have (a definition that was removed).
    [[nodiscard]] std::optional<inventory::Spell> loadSpell(const content::Catalog& catalog, const SpellSave& saved);
    [[nodiscard]] std::optional<inventory::Turret> loadTurret(const content::Catalog& catalog, const TurretSave& saved);

    // every spell slot and turret mount
    void saveInventory(const inventory::Inventory& inventory, RunSave& run);
    // Fills an empty inventory from the run's slots; what the catalog can't make is left out.
    void loadInventory(const content::Catalog& catalog, const RunSave& run, inventory::Inventory& inventory);
}

#endif //METEORSHIP_RUNSTATE_H
