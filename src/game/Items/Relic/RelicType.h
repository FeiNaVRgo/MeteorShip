#ifndef METEORSHIP_RELICTYPE_H
#define METEORSHIP_RELICTYPE_H

// Relics as a kind of item (game/Items/ItemType.h): what a file in assets/entities/relics says
// (CUSTOM_ENTITIES.md, Relics), a relic's card, and what a saved run keeps of one.

#include <array>
#include <memory>
#include <string>
#include <string_view>

#include "engine/Core/Reflection.h"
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
        // a relic looks like its origin
        static constexpr auto Looks = [] {
            constexpr auto origins = engine::core::enumValues<inventory::RelicOrigin>;
            std::array<std::string_view, origins.size()> looks{};
            for (std::size_t i = 0; i < origins.size(); ++i) looks[i] = engine::core::enumNameView(origins[i]);
            return looks;
        }();
        // no slots: they are a list, one of each. (The price is its quality's: see read)
        static constexpr KindInfo info{.price = 60, .color = {244, 234, 208}, .oneOfEach = true, .looks = Looks};

        // What it costs and at which loot tiers it turns up, and how often, come from its quality
        // unless the file has a "price" or a "spawn" of its own.
        static RelicDefinition read(const Reader& file, content::ItemDefinition common, const content::LoadContext& context);
        // The stats it changes, by how much, and its abilities: as it is by itself, or as strong as
        // the reactor makes it, with what its stats grew during the run (ship::GivenTrait). A number
        // in {} in its description grows with its strength.
        static inventory::ItemInfo describe(const inventory::Relic& relic, float strength = 1.f, float growth = 0.f);
        static std::string_view lookOf(const inventory::Relic& relic) { return engine::core::enumNameView(relic.getOrigin()); }
        static RelicSave save(const inventory::Relic& relic) { return {.id = relic.getId()}; }
        static void restore(inventory::Relic&, const RelicSave&, const content::Catalog&) {}
        static std::shared_ptr<const ship::Trait> traitOf(const inventory::Relic& relic) { return relic.getTrait(); }
    };
}

#endif //METEORSHIP_RELICTYPE_H
