#ifndef METEORSHIP_ITEMTYPE_H
#define METEORSHIP_ITEMTYPE_H

// A kind of item's descriptor: everything the game has to know about the kind, in one place.
// ItemType<Spell> is in game/Items/Spell, ItemType<Turret> in game/Items/Turret. The definition
// loader, the catalog, the inventory, saves, cards and what a save file has found all work from
// it, for whatever kinds inventory::ItemTypes lists (game/Items/ItemTypes.h has the ways to ask).
// CUSTOM_ENTITIES.md, Adding a kind of item, goes through making one; this is all it can have:
//
//   template<>
//   struct ItemType<inventory::Relic> {
//       // what a file in assets/entities/relics says: an ItemDefinition with the Relic, as
//       // `item`, that the catalog hands out copies of
//       using Definition = RelicDefinition;
//       // what a saved run keeps of one: its definition's `id`, and what changes during a run
//       // (written field by field, so the names are the save's)
//       using Saved = RelicSave;
//       static constexpr KindInfo info{.price = 60, .color = {255, 220, 120}, .oneOfEach = true};
//
//       // its file; `common` is what every item's says, read already. A mistake: file.fail(...)
//       static Definition read(const Reader& file, content::ItemDefinition common, const content::LoadContext& context);
//       static inventory::ItemInfo describe(const inventory::Relic& relic); // its card
//       static Saved save(const inventory::Relic& relic);
//       // puts what was saved onto `relic`, a copy of the catalog's
//       static void restore(inventory::Relic& relic, const Saved& saved, const content::Catalog& catalog);
//   };
//
// and, for a kind that needs them:
//
//       // the enum of the "type" in its files (a spell's: projectile, modifier...), kept in
//       // Definition::type; loot tables can ask for one
//       using Types = SpellKind;
//       // before the catalog takes it: finds what it names there (a turret's spells). A kind
//       // comes after those it names in ItemTypes.
//       static void resolve(Definition& definition, const content::Catalog& catalog);
//       // calls f with every item in it (a turret's spells): finding it finds them too
//       template<typename F> static void forEachInside(const inventory::Turret& turret, F&& f);
//       // the look on its card (ItemInfo::look), for a kind whose items don't all look alike;
//       // without it they look as the kind is called ("turret", "turret-fill" in look.json)
//       static std::string_view lookOf(const inventory::Spell& spell);
//       // What it does for the ship that holds it: stats, abilities and hooks, as its file says
//       // (content::readTrait); nullptr for one that does nothing. Kinds without it do nothing
//       // by being held, as spells and turrets (Ship/Traits.h, ItemTraits.h).
//       static std::shared_ptr<const ship::Trait> traitOf(const inventory::Relic& relic);

#include <cstddef>
#include <span>
#include <string_view>

#include <SFML/Graphics/Color.hpp>

#include "game/Inventory/ItemKind.h"

namespace ms::content {
    class Catalog;
    struct ItemDefinition;
    struct LoadContext;
}

namespace ms::engine::files::json {
    class Reader;
}

namespace ms::items {
    using engine::files::json::Reader;

    // the plain facts about a kind
    struct KindInfo {
        int price = 0;                      // in the shop, for one whose file has no "price"
        sf::Color color = sf::Color::White; // what one without an icon is drawn in, lying in space

        // ---- how the ship carries them (inventory::Inventory) ----
        // The slots it has for them, which the player moves them between. 0: none; they are a
        // list, and it takes as many as it gets.
        std::size_t slots = 0;
        bool oneOfEach = false; // it takes only one with the same id (and none is offered again)
        // for a kind with slots, what the player reads:
        std::string_view noRoom;       // all are full, {} being the item: "No free spell slot for {}. ..."
        std::string_view noRoomButton; // the same on the shop's button: "NO SLOT"
        std::string_view wrongSlot;    // dropped on another kind's: "Turrets go on turret mounts."
        // The looks its items can have (ItemInfo::look); empty for a kind whose items all look
        // alike. The loadout says what each colour means, for a kind with slots.
        std::span<const std::string_view> looks;
    };

    // the KindInfo of that kind's descriptor
    [[nodiscard]] const KindInfo& infoOf(inventory::ItemKind kind);

    template<typename T>
    struct ItemType; // one for every class in inventory::ItemTypes
}

#endif //METEORSHIP_ITEMTYPE_H
