#include "game/Items/Relic/RelicType.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "engine/Files/Json.h"
#include "game/Content/LoadContext.h"
#include "game/Content/TraitDefinition.h"
#include "game/Ship/Traits.h"

namespace ms::items {
    using namespace inventory;

    namespace {
        // What a quality means: the price, and how often one of its relics turns up at each loot
        // tier (0 to MaxLootTier) against any other relic. The better it is the later it starts, and
        // against the plainer ones it turns up more and more.
        struct QualityInfo {
            int price;
            std::array<float, content::MaxLootTier + 1> weights;
        };
        constexpr std::array<QualityInfo, 6> Qualities{{
            {.price = 60, .weights = {10.f, 10.f, 9.f, 8.f, 7.f, 6.f, 5.f}},     // common
            {.price = 85, .weights = {4.f, 6.f, 7.f, 8.f, 8.f, 8.f, 8.f}},       // uncommon
            {.price = 120, .weights = {1.f, 2.f, 4.f, 5.f, 6.f, 7.f, 7.f}},      // rare
            {.price = 160, .weights = {0.f, 0.5f, 1.f, 2.f, 3.f, 4.f, 5.f}},     // epic
            {.price = 220, .weights = {0.f, 0.f, 0.3f, 1.f, 1.5f, 2.f, 3.f}},    // legendary
            {.price = 300, .weights = {0.f, 0.f, 0.f, 0.2f, 0.5f, 1.f, 1.5f}},   // mythic
        }};
#if defined(__cpp_impl_reflection) // clangd can't count the qualities
        static_assert(Qualities.size() == engine::core::enumValues<RelicQuality>.size(), "a quality has no price and weights");
#endif

        const QualityInfo& infoOf(const RelicQuality quality) { return Qualities[static_cast<std::size_t>(quality)]; }

        content::SpawnTiers spawnOf(const RelicQuality quality) {
            content::SpawnTiers spawn;
            const auto& weights = infoOf(quality).weights;
            for (std::size_t tier = 0; tier < weights.size(); ++tier) {
                if (weights[tier] <= 0.f) continue;
                spawn.tiers.push_back(static_cast<int>(tier));
                spawn.weights.push_back(weights[tier]);
            }
            return spawn;
        }

        // "repairs {5} hull" at 1.5: "repairs 7.5 hull"; nullopt when a {} holds no number
        std::optional<std::string> atStrength(const std::string_view text, const float strength) {
            std::string result;
            for (std::size_t at = 0; at < text.size();) {
                if (text[at] != '{') {
                    result += text[at++];
                    continue;
                }
                const auto end = text.find('}', at);
                if (end == std::string_view::npos) return std::nullopt;
                float number = 0.f;
                const auto* last = text.data() + end;
                if (const auto [read, error] = std::from_chars(text.data() + at + 1, last, number); error != std::errc{} || read != last) {
                    return std::nullopt;
                }
                result += formatNumber(number * strength);
                at = end + 1;
            }
            return result;
        }

        // "legendary" -> "Legendary"
        template<typename E>
        std::string title(const E value) {
            std::string name(engine::core::enumNameView(value));
            if (!name.empty() && name.front() >= 'a' && name.front() <= 'z') name.front() = static_cast<char>(name.front() - 'a' + 'A');
            return name;
        }
    }

    RelicDefinition ItemType<Relic>::read(const Reader& file, content::ItemDefinition common, const content::LoadContext& context) {
        auto trait = content::readTrait(file, context);
        if (!trait) file.fail("a relic needs 'stats', 'behavior' or 'abilities', or it does nothing");
        const auto quality = file.required<RelicQuality>("quality");
        auto description = file.get<std::string>("description", {});
        if (!atStrength(description, 1.f)) file.fail("'description': what is in {} must be a number");
        if (!file.has("price")) common.price = infoOf(quality).price;
        if (!file.has("spawn")) common.spawn = spawnOf(quality);
        return {std::move(common), Relic{file.required<std::string>("name"), std::move(description),
                                         file.required<RelicOrigin>("origin"), quality, context.icon(file), std::move(trait)}};
    }

    ItemInfo ItemType<Relic>::describe(const Relic& relic, const float strength) {
        ItemInfo info{.name = relic.getName(), .kind = "Relic", .label = title(relic.getOrigin()) + " relic",
                      .quality = ItemQuality{.name = title(relic.getQuality()), .rank = static_cast<int>(relic.getQuality()) + 1},
                      .look = std::string(lookOf(relic)), .description = atStrength(relic.getDescription(), strength).value_or(""), .icon = relic.getIcon()};
        const auto& trait = *relic.getTrait();
        const bool stronger = strength > 1.f;
        const auto stats = trait.stats.at(strength);
        for (const auto& stat : ship::ShipStatList) {
            const float value = stats.*stat.value;
            if (value == 1.f) continue;
            info.stats.push_back({std::string(stat.label), formatSigned((value - 1.f) * 100.f) + "%", stronger && value > 1.f});
        }
        for (const auto& ability : trait.abilities) {
            info.stats.push_back({"Ability", ability.name});
            if (ability.duration > 0.f) info.stats.push_back({"Lasts", formatNumber(ability.duration * strength) + " s", stronger});
            if (ability.cooldown > 0.f) info.stats.push_back({"Cooldown", formatNumber(ability.cooldown) + " s"});
        }
        if (stronger) info.stats.push_back({"Linked", formatSigned((strength - 1.f) * 100.f) + "%", true});
        return info;
    }
}
