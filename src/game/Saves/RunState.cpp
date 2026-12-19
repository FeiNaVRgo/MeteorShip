#include "game/Saves/RunState.h"

#include <algorithm>
#include <utility>

#include "engine/Core/Log.h"
#include "game/Content/Catalog.h"

namespace ms::saves {
    SpellSave saveSpell(const inventory::Spell& spell) {
        return {.id = spell.getId(), .uses = spell.getStats().uses};
    }

    TurretSave saveTurret(const inventory::Turret& turret) {
        TurretSave saved{.id = turret.getId(),
                         .spells = {},
                         .manual = turret.getTargetMode() == inventory::TurretTargetMode::Manual,
                         .mana = turret.getMana()};
        for (const auto& slot : turret.getSpells()) {
            saved.spells.push_back(slot ? std::optional(saveSpell(*slot)) : std::nullopt);
        }
        return saved;
    }

    std::optional<inventory::Spell> loadSpell(const content::Catalog& catalog, const SpellSave& saved) {
        const auto* known = catalog.findSpell(saved.id);
        if (!known) {
            engine::log::writeOnce<engine::log::Level::Warn>(
                "saved spell " + saved.id, "The saved run has spell '{}', which no definition has any more; it is left out",
                saved.id);
            return std::nullopt;
        }
        inventory::Spell spell = *known;
        // casts it had left; a spell with unlimited uses stays unlimited
        if (saved.uses && spell.getStats().uses) spell.getStats().uses = std::max(0, *saved.uses);
        return spell;
    }

    std::optional<inventory::Turret> loadTurret(const content::Catalog& catalog, const TurretSave& saved) {
        const auto* known = catalog.findTurret(saved.id);
        if (!known) {
            engine::log::writeOnce<engine::log::Level::Warn>(
                "saved turret " + saved.id, "The saved run has turret '{}', which no definition has any more; it is left out",
                saved.id);
            return std::nullopt;
        }
        inventory::Turret turret = *known;
        // the slots as they were, not as the file loads it
        for (std::size_t slot = 0; slot < turret.capacity(); ++slot) {
            const auto* entry = slot < saved.spells.size() && saved.spells[slot] ? &*saved.spells[slot] : nullptr;
            if (const auto spell = entry ? loadSpell(catalog, *entry) : std::nullopt) {
                (void)turret.setSpell(slot, *spell);
            } else {
                (void)turret.clearSpell(slot);
            }
        }
        turret.setTargetMode(saved.manual ? inventory::TurretTargetMode::Manual : inventory::TurretTargetMode::Automatic);
        if (saved.mana) turret.setMana(*saved.mana);
        return turret;
    }

    namespace {
        // which of an ItemSave's fields a kind of item goes in
        struct Saving {
            ItemSave operator()(const inventory::Spell& spell) const { return {.spell = saveSpell(spell), .turret = {}}; }
            ItemSave operator()(const inventory::Turret& turret) const { return {.spell = {}, .turret = saveTurret(turret)}; }
        };
    }

    ItemSave saveItem(const inventory::Item& item) { return item.visit(Saving{}); }

    std::optional<inventory::Item> loadItem(const content::Catalog& catalog, const ItemSave& saved) {
        if (saved.spell) return loadSpell(catalog, *saved.spell);
        if (saved.turret) return loadTurret(catalog, *saved.turret);
        return std::nullopt;
    }

    InventorySave saveInventory(const inventory::Inventory& inventory) {
        const auto loadout = inventory.saveLoadout();
        InventorySave saved;
        for (const auto& slot : loadout.spells) saved.spells.push_back(slot ? std::optional(saveSpell(*slot)) : std::nullopt);
        for (const auto& mount : loadout.turrets) {
            saved.turrets.push_back(mount ? std::optional(saveTurret(*mount)) : std::nullopt);
        }
        return saved;
    }

    void loadInventory(const content::Catalog& catalog, const InventorySave& saved, inventory::Inventory& inventory) {
        auto loadout = inventory.saveLoadout();
        for (std::size_t slot = 0; slot < loadout.spells.size() && slot < saved.spells.size(); ++slot) {
            if (saved.spells[slot]) loadout.spells[slot] = loadSpell(catalog, *saved.spells[slot]);
        }
        for (std::size_t mount = 0; mount < loadout.turrets.size() && mount < saved.turrets.size(); ++mount) {
            if (saved.turrets[mount]) loadout.turrets[mount] = loadTurret(catalog, *saved.turrets[mount]);
        }
        inventory.restoreLoadout(loadout);
    }
}
