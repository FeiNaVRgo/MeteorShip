#ifndef METEORSHIP_ITEMTRAITS_H
#define METEORSHIP_ITEMTRAITS_H

// What the items the ship holds do for it: the traits of those whose kind has any (traitOf in
// its descriptor, ItemType.h), for ship::setItemTraits.

#include <vector>

namespace ms::inventory {
    class Inventory;
}
namespace ms::ship {
    struct NamedTrait;
}

namespace ms::items {
    // Of every item in the ship's own slots and lists, kind by kind, each in the order it has
    // them (so the order a list got them); not of those inside another (a turret's spells).
    // Each goes by its kind and id: "relic:coolant".
    [[nodiscard]] std::vector<ship::NamedTrait> traitsIn(const inventory::Inventory& inventory);
}

#endif //METEORSHIP_ITEMTRAITS_H
