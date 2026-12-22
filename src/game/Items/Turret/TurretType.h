#ifndef METEORSHIP_TURRETTYPE_H
#define METEORSHIP_TURRETTYPE_H

// Turrets as a kind of item (game/Items/ItemType.h): what a file in assets/entities/turrets
// says (CUSTOM_ENTITIES.md, Turrets), a turret's card, and what a saved run keeps of one. What a
// turret does is game/Inventory/Turret.h.

#include <optional>
#include <string>
#include <vector>

#include "game/Content/Definitions.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Turret.h"
#include "game/Items/ItemType.h"
#include "game/Items/Spell/SpellType.h"

namespace ms::items {
    struct TurretDefinition : content::ItemDefinition {
        inventory::Turret item;
        std::vector<std::string> spells; // "spells": spell ids, one per slot
    };

    struct TurretSave {
        std::string id;
        std::vector<std::optional<SpellSave>> spells; // its slots, in deck order
        bool manual = false;                          // aims at the mouse instead of by itself
        std::optional<float> mana;
    };

    template<>
    struct ItemType<inventory::Turret> {
        using Definition = TurretDefinition;
        using Saved = TurretSave;
        static constexpr KindInfo info{.price = 80,
                                       .color = {255, 160, 90},
                                       .slots = 4, // every ship file has that many mounts at least
                                       .noRoom = "No free turret mount for {}. Throw one out to make room.",
                                       .noRoomButton = "NO MOUNT",
                                       .wrongSlot = "Turrets go on turret mounts."};

        // One without an "icon" gets a sprite drawn from its stats by draw_turret in
        // scripts/lua/turrets/look.lua.
        static TurretDefinition read(const Reader& file, content::ItemDefinition common, const content::LoadContext& context);
        // puts the spells its file names into its slots, so every copy comes loaded
        static void resolve(TurretDefinition& definition, const content::Catalog& catalog);
        // its stats, and how it is doing now: mana, and the recharge when it is recharging
        static inventory::ItemInfo describe(const inventory::Turret& turret);
        static TurretSave save(const inventory::Turret& turret);
        // the slots as they were, not as its file loads it
        static void restore(inventory::Turret& turret, const TurretSave& saved, const content::Catalog& catalog);

        template<typename F>
        static void forEachInside(const inventory::Turret& turret, F&& f) {
            for (const auto& spell : turret.getSpells()) {
                if (spell) f(*spell);
            }
        }
    };
}

#endif //METEORSHIP_TURRETTYPE_H
