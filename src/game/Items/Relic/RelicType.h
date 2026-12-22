#ifndef METEORSHIP_RELICTYPE_H
#define METEORSHIP_RELICTYPE_H

// Relics as a kind of item (game/Items/ItemType.h): what a file in assets/entities/relics says
// (CUSTOM_ENTITIES.md, Relics), a relic's card, and what a saved run keeps of one.

#include <memory>
#include <string>

#include "game/Content/Definitions.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Items/ItemType.h"
#include "game/Items/Relic/Relic.h"

namespace ms::items {
    struct RelicDefinition : content::ItemDefinition {
        inventory::Relic item;
    };

    // which one; what its script keeps is saved with the ship's traits
    struct RelicSave {
        std::string id;
    };

    template<>
    struct ItemType<inventory::Relic> {
        using Definition = RelicDefinition;
        using Saved = RelicSave;
        // no slots: they are a list, one of each
        static constexpr KindInfo info{.price = 120, .color = {244, 234, 208}, .oneOfEach = true};

        static RelicDefinition read(const Reader& file, content::ItemDefinition common, const content::LoadContext& context);
        // the stats it changes, by how much, and its abilities
        static inventory::ItemInfo describe(const inventory::Relic& relic);
        static RelicSave save(const inventory::Relic& relic) { return {.id = relic.getId()}; }
        static void restore(inventory::Relic&, const RelicSave&, const content::Catalog&) {}
        static std::shared_ptr<const ship::Trait> traitOf(const inventory::Relic& relic) { return relic.getTrait(); }
    };
}

#endif //METEORSHIP_RELICTYPE_H
