#ifndef METEORSHIP_RUNSTATE_H
#define METEORSHIP_RUNSTATE_H

// Turning what a run has into save data and back (SaveData.h): spells and turrets by
// their definition id (with the uses, slots and mana that change during a run), and the
// world's entities as chunk recipes, including those the chunks store whole in memory.

#include <optional>
#include <string>
#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/Spatial/ChunkStore.h"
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

    // What a saved run keeps of an entity: its chunk recipe (world::describeForUnload), and
    // also one for what chunks store whole in memory: bodies whose kind says keep_whole
    // (made again from their kind and seed), spells and turrets lying in space, and scrap
    // that runs out. Nullopt for the rest (the ship, shots, a script's pickups).
    [[nodiscard]] std::optional<engine::spatial::EntityRecipe> describeForSave(engine::ecs::ECS& ecs, engine::ecs::Entity entity);

    // an Item recipe's `data`: the item, as JSON
    [[nodiscard]] boost::json::value itemData(const ItemSave& item);
    [[nodiscard]] std::optional<ItemSave> readItemData(const boost::json::value& data);

    // a recipe as the file keeps it, its kind as world::RecipeKind's number; nullopt for a
    // kind this build doesn't know (left out)
    [[nodiscard]] std::optional<EntitySave> toSave(const engine::spatial::EntityRecipe& recipe);
    [[nodiscard]] std::optional<engine::spatial::EntityRecipe> fromSave(const EntitySave& saved);
    [[nodiscard]] std::vector<ChunkSaveData> toSave(const std::vector<engine::spatial::ChunkRecord>& records);
    [[nodiscard]] std::vector<engine::spatial::ChunkRecord> fromSave(const std::vector<ChunkSaveData>& chunks);
}

#endif //METEORSHIP_RUNSTATE_H
