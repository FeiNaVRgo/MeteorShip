#include "game/Items/ItemTraits.h"

#include <string>
#include <utility>

#include "game/Inventory/Inventory.h"
#include "game/Items/ItemTypes.h"
#include "game/Ship/Traits.h"

namespace ms::items {
    std::vector<ship::NamedTrait> traitsIn(const inventory::Inventory& inventory) {
        std::vector<ship::NamedTrait> traits;
        ItemTypes::forEach([&]<typename T>() {
            if constexpr (HasTraits<T>) {
                for (const auto& slot : inventory.slots<T>()) {
                    if (!slot) continue;
                    if (auto trait = ItemType<T>::traitOf(*slot)) {
                        traits.push_back({std::string(inventory::nameOf(inventory::kindOf<T>)) + ":" + slot->getId(), std::move(trait)});
                    }
                }
            }
        });
        return traits;
    }
}
