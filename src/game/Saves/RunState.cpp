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

    void saveInventory(const inventory::Inventory& inventory, RunSave& run) {
        const auto loadout = inventory.saveLoadout();
        run.spells.clear();
        run.turrets.clear();
        for (const auto& slot : loadout.spells) run.spells.push_back(slot ? std::optional(saveSpell(*slot)) : std::nullopt);
        for (const auto& mount : loadout.turrets) {
            run.turrets.push_back(mount ? std::optional(saveTurret(*mount)) : std::nullopt);
        }
    }

    void loadInventory(const content::Catalog& catalog, const RunSave& run, inventory::Inventory& inventory) {
        auto loadout = inventory.saveLoadout();
        for (std::size_t slot = 0; slot < loadout.spells.size() && slot < run.spells.size(); ++slot) {
            if (run.spells[slot]) loadout.spells[slot] = loadSpell(catalog, *run.spells[slot]);
        }
        for (std::size_t mount = 0; mount < loadout.turrets.size() && mount < run.turrets.size(); ++mount) {
            if (run.turrets[mount]) loadout.turrets[mount] = loadTurret(catalog, *run.turrets[mount]);
        }
        inventory.restoreLoadout(loadout);
    }
}
