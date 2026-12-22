#include "game/Items/Relic/RelicType.h"

#include <string>
#include <utility>

#include "engine/Files/Json.h"
#include "game/Content/LoadContext.h"
#include "game/Content/TraitDefinition.h"
#include "game/Ship/Traits.h"

namespace ms::items {
    using namespace inventory;

    RelicDefinition ItemType<Relic>::read(const Reader& file, content::ItemDefinition common, const content::LoadContext& context) {
        auto trait = content::readTrait(file, context);
        if (!trait) file.fail("a relic needs 'stats', 'behavior' or 'abilities', or it does nothing");
        return {std::move(common), Relic{file.required<std::string>("name"), file.get<std::string>("description", {}),
                                         context.icon(file), std::move(trait)}};
    }

    ItemInfo ItemType<Relic>::describe(const Relic& relic) {
        ItemInfo info{.name = relic.getName(), .kind = "Relic", .look = "relic", .description = relic.getDescription(),
                      .icon = relic.getIcon()};
        const auto& trait = *relic.getTrait();
        for (const auto& stat : ship::ShipStatList) {
            const float value = trait.stats.*stat.value;
            if (value != 1.f) info.stats.push_back({std::string(stat.label), formatSigned((value - 1.f) * 100.f) + "%"});
        }
        for (const auto& ability : trait.abilities) {
            info.stats.push_back({"Ability", ability.name});
            if (ability.duration > 0.f) info.stats.push_back({"Lasts", formatNumber(ability.duration) + " s"});
            if (ability.cooldown > 0.f) info.stats.push_back({"Cooldown", formatNumber(ability.cooldown) + " s"});
        }
        return info;
    }
}
