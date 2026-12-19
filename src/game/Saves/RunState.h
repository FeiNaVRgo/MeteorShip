#ifndef METEORSHIP_RUNSTATE_H
#define METEORSHIP_RUNSTATE_H

// Turning spells and turrets into save data and back (SaveData.h): by their definition
// id, with the uses, slots and mana that change during a run. The rest of a run is saved
// as it is (SceneMain::listRunParts), and its entities as chunk records
// (engine/Spatial/ChunkMap.h, exportChunks).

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
    // the same for either (nullopt for one that holds nothing, too)
    [[nodiscard]] ItemSave saveItem(const inventory::Item& item);
    [[nodiscard]] std::optional<inventory::Item> loadItem(const content::Catalog& catalog, const ItemSave& saved);

    // every spell slot and turret mount
    [[nodiscard]] InventorySave saveInventory(const inventory::Inventory& inventory);
    // Fills the inventory's slots from the saved ones (an empty saved slot leaves it as
    // it is); what the catalog can't make is left out.
    void loadInventory(const content::Catalog& catalog, const InventorySave& saved, inventory::Inventory& inventory);
}

#endif //METEORSHIP_RUNSTATE_H
