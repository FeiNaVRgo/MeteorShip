#ifndef METEORSHIP_SPELLTYPE_H
#define METEORSHIP_SPELLTYPE_H

// Spells as a kind of item (game/Items/ItemType.h): what a file in assets/entities/spells says
// (CUSTOM_ENTITIES.md, Spells), a spell's card, and what a saved run keeps of one. What a spell
// does is game/Inventory/Spell.h.

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "game/Content/Definitions.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Items/ItemType.h"

namespace ms::items {
    // "type" in a spell's file
    enum class SpellKind { Projectile, StaticProjectile, Modifier, Material, Other, Multicast, Utility };

    struct SpellDefinition : content::ItemDefinition {
        std::string type = "projectile"; // the SpellKind's name; loot tables can ask for one
        inventory::Spell item;
    };

    struct SpellSave {
        std::string id;
        std::optional<int> uses; // casts left, for a spell with limited uses
    };

    template<>
    struct ItemType<inventory::Spell> {
        using Definition = SpellDefinition;
        using Saved = SpellSave;
        using Types = SpellKind;
        // (each has its colours in look.json: "projectile", "projectile-fill"...)
        static constexpr std::array<std::string_view, 5> Looks{"projectile", "modifier", "multicast", "trigger", "utility"};
        static constexpr KindInfo info{.price = 25,
                                       .color = {140, 190, 255},
                                       .slots = 12,
                                       .noRoom = "No free spell slot for {}. Throw something out to make room.",
                                       .noRoomButton = "NO SLOT",
                                       .wrongSlot = "Spells go in spell slots.",
                                       .looks = Looks};

        static SpellDefinition read(const Reader& file, content::ItemDefinition common, const content::LoadContext& context);
        // Every stat the spell sets. Modifiers and multicasts change the spells after them, so
        // their numbers are shown as changes ("+10"); so are cast delay, recharge time and
        // spread, which add to the turret's.
        static inventory::ItemInfo describe(const inventory::Spell& spell);
        // one of Looks
        static std::string_view lookOf(const inventory::Spell& spell);
        static SpellSave save(const inventory::Spell& spell);
        static void restore(inventory::Spell& spell, const SpellSave& saved, const content::Catalog& catalog);
    };
}

#endif //METEORSHIP_SPELLTYPE_H
