#include "game/Run/Loot.h"

#include <algorithm>
#include <utility>

#include "engine/Core/Log.h"

namespace ms::run {
    namespace {
        // nested tables deeper than this are a loop (a names b names a)
        constexpr int MaxDepth = 8;

        bool allowed(const LootContext& context, const inventory::ItemKind kind, const std::string_view id) {
            return !context.available || !*context.available || (*context.available)(kind, id);
        }

        template<typename Candidates, typename Fits>
        std::optional<std::string> pickAtTier(const Candidates& candidates, const int tier, const Fits& fits,
                                              engine::core::Random& random) {
            // the tier asked for; failing that the nearest below, then the nearest above
            std::vector<int> order;
            for (int t = std::clamp(tier, 0, content::MaxLootTier); t >= 0; --t) order.push_back(t);
            for (int t = std::clamp(tier, 0, content::MaxLootTier) + 1; t <= content::MaxLootTier; ++t) order.push_back(t);
            for (const int at : order) {
                float total = 0.f;
                for (const auto& candidate : candidates) {
                    if (fits(candidate)) total += candidate.spawn.weightAt(at);
                }
                if (total <= 0.f) continue;
                float roll = random.uniform(0.f, total);
                const std::string* last = nullptr;
                for (const auto& candidate : candidates) {
                    if (!fits(candidate)) continue;
                    const float weight = candidate.spawn.weightAt(at);
                    if (weight <= 0.f) continue;
                    if (roll < weight) return candidate.id;
                    roll -= weight;
                    last = &candidate.id;
                }
                if (last) return *last; // only reached through rounding
            }
            return std::nullopt;
        }
    }

    int lootTierOfWave(const int wave) {
        return std::clamp((wave - 1) / WavesPerLootTier, 0, content::MaxLootTier);
    }

    int lootTierOfDistance(const int distance) {
        return std::clamp(distance / ChunksPerLootTier, 0, content::MaxLootTier);
    }

    void LootTables::addTable(content::LootTableDefinition table) {
        auto id = table.id;
        tables.insert_or_assign(std::move(id), std::move(table));
    }

    void LootTables::addItem(inventory::ItemRef item, content::SpawnTiers spawn, std::string type) {
        items[item.kind].push_back({std::move(item.id), std::move(type), std::move(spawn)});
    }

    const content::LootTableDefinition* LootTables::findTable(const std::string_view id) const {
        const auto found = tables.find(id);
        return found == tables.end() ? nullptr : &found->second;
    }

    bool LootTables::hasItem(const inventory::ItemKind kind, const std::string_view id) const {
        return std::ranges::contains(items[kind], id, &Candidate::id);
    }

    bool LootTables::canGet(const inventory::ItemKind kind, const std::string_view id, const LootContext& context) const {
        return hasItem(kind, id) && allowed(context, kind, id);
    }

    int LootTables::tierOf(const content::LootTableDefinition& table, const LootContext& context) const {
        if (context.tier) return std::clamp(*context.tier, 0, content::MaxLootTier);
        const int byWave = lootTierOfWave(context.wave);
        const int byDistance = lootTierOfDistance(context.distance);
        int tier = 0;
        switch (table.tier) {
            case content::LootTier::Source: tier = context.inSpace ? byDistance : byWave; break;
            case content::LootTier::Wave: tier = byWave; break;
            case content::LootTier::Distance: tier = byDistance; break;
            case content::LootTier::Highest: tier = std::max(byWave, byDistance); break;
            case content::LootTier::Fixed: tier = table.fixedTier; break;
        }
        return std::clamp(tier + table.tierOffset, 0, content::MaxLootTier);
    }

    std::optional<inventory::ItemRef> LootTables::pick(const inventory::ItemKind kind, const std::string_view type,
                                                       const int tier, const LootContext& context,
                                                       engine::core::Random& random) const {
        auto id = pickAtTier(items[kind], tier, [&](const Candidate& item) {
            return (type.empty() || item.type == type) && allowed(context, kind, item.id);
        }, random);
        if (!id) return std::nullopt;
        return inventory::ItemRef{.kind = kind, .id = std::move(*id)};
    }

    bool LootTables::canGive(const content::LootEntry& entry, const int tier, const LootContext& context,
                             const int depth) const {
        using Kind = content::LootEntry::Kind;
        switch (entry.kind) {
            case Kind::Item: return canGet(entry.item, entry.id, context);
            case Kind::ItemId:
                return std::ranges::any_of(inventory::AllItemKinds, [&](const inventory::ItemKind kind) {
                    return canGet(kind, entry.id, context);
                });
            case Kind::Any:
                return std::ranges::any_of(items[entry.item], [&](const Candidate& item) {
                    return !item.spawn.never && (entry.type.empty() || item.type == entry.type) &&
                           allowed(context, entry.item, item.id);
                });
            case Kind::Scrap:
            case Kind::Nothing: return true;
            case Kind::Table: {
                const auto* table = findTable(entry.id);
                if (!table || depth >= MaxDepth) return false;
                return std::ranges::any_of(table->entries, [&](const content::LootEntry& line) {
                    return line.weight > 0.f && canGive(line, tier, context, depth + 1);
                });
            }
        }
        return false;
    }

    void LootTables::give(const content::LootEntry& entry, const int tier, const LootContext& context,
                          engine::core::Random& random, std::vector<LootDrop>& drops, const int depth) const {
        using Kind = content::LootEntry::Kind;
        switch (entry.kind) {
            case Kind::Item: drops.push_back({.item = inventory::ItemRef{entry.item, entry.id}}); return;
            case Kind::ItemId:
                // the first kind that has it (a spell before a turret)
                for (const auto kind : inventory::AllItemKinds) {
                    if (!canGet(kind, entry.id, context)) continue;
                    drops.push_back({.item = inventory::ItemRef{kind, entry.id}});
                    return;
                }
                return;
            case Kind::Any:
                if (auto item = pick(entry.item, entry.type, tier, context, random)) drops.push_back({.item = std::move(item)});
                return;
            case Kind::Scrap: drops.push_back({.scrap = random.integer(entry.scrapLeast, entry.scrapMost)}); return;
            case Kind::Nothing: return;
            case Kind::Table:
                // the nested table rolls at its own tier, in the same context
                if (const auto* table = findTable(entry.id)) rollInto(*table, context, random, drops, depth + 1);
                return;
        }
    }

    void LootTables::rollInto(const content::LootTableDefinition& table, const LootContext& context,
                              engine::core::Random& random, std::vector<LootDrop>& drops, const int depth,
                              const std::optional<float> chance) const {
        if (depth > MaxDepth) {
            engine::log::writeOnce<engine::log::Level::Warn>(
                "loot loop " + table.id, "Loot table '{}' names tables that name it again; the loop is cut off", table.id);
            return;
        }
        const float dropChance = std::clamp(chance.value_or(table.chance), 0.f, 1.f);
        if (dropChance < 1.f && !random.chance(dropChance)) return;
        const int tier = tierOf(table, context);
        // only the lines that can give something available take part
        std::vector<const content::LootEntry*> lines;
        float total = 0.f;
        for (const auto& entry : table.entries) {
            if (entry.weight > 0.f && canGive(entry, tier, context, depth)) {
                lines.push_back(&entry);
                total += entry.weight;
            }
        }
        if (lines.empty()) return;
        for (int roll = 0; roll < table.rolls; ++roll) {
            float at = random.uniform(0.f, total);
            const content::LootEntry* picked = lines.back();
            for (const auto* line : lines) {
                if (at < line->weight) {
                    picked = line;
                    break;
                }
                at -= line->weight;
            }
            give(*picked, tier, context, random, drops, depth);
        }
    }

    std::vector<LootDrop> LootTables::roll(const std::string_view id, const LootContext& context,
                                           engine::core::Random& random, const std::optional<float> chance) const {
        std::vector<LootDrop> drops;
        const auto* table = findTable(id);
        if (!table) {
            engine::log::writeOnce<engine::log::Level::Warn>("unknown loot table " + std::string(id),
                                                                     "No loot table '{}' (assets/loot)", id);
            return drops;
        }
        rollInto(*table, context, random, drops, 0, chance);
        return drops;
    }
}
