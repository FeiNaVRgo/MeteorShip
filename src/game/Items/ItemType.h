#ifndef METEORSHIP_ITEMTYPE_H
#define METEORSHIP_ITEMTYPE_H

// A kind of item's descriptor: everything the game has to know about the kind, in one place.
// ItemType<Spell> is in game/Items/Spell, ItemType<Turret> in game/Items/Turret. The definition
// loader, the catalog, saves, cards and what a save file has found all work from it, for
// whatever kinds inventory::ItemTypes lists (game/Items/ItemTypes.h has the ways to ask).
//
//   template<>
//   struct ItemType<inventory::Relic> {
//       // what a file in assets/entities/relics says: an ItemDefinition with the Relic, as
//       // `item`, that the catalog hands out copies of
//       using Definition = RelicDefinition;
//       // what a saved run keeps of one: its definition's `id`, and what changes during a run
//       // (written field by field, so the names are the save's)
//       using Saved = RelicSave;
//       static constexpr KindInfo info{.price = 60, .color = {255, 220, 120}};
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

#include <SFML/Graphics/Color.hpp>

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
        int price = 0;                     // in the shop, for one whose file has no "price"
        sf::Color color = sf::Color::White; // what one without an icon is drawn in, lying in space
    };

    template<typename T>
    struct ItemType; // one for every class in inventory::ItemTypes
}

#endif //METEORSHIP_ITEMTYPE_H
