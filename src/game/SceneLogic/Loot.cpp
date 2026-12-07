#include "game/SceneLogic/Loot.h"

#include <algorithm>
#include <utility>

#include "engine/Utility/Log.h"

namespace ms::scene_logic {
    namespace {
        // nested tables deeper than this are a loop (a names b names a)
        constexpr int MaxDepth = 8;

        bool allowed(const LootContext& context, const LootDrop::Kind kind, const std::string_view id) {
            return !context.available || !*context.available || (*context.available)(kind, id);
        }

        template<typename Candidates, typename Fits>
        std::optional<std::string> pick(const Candidates& candidates, const int tier, const Fits& fits,
                                        engine::utility::Random& random) {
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

    void LootTables::addSpell(std::string id, std::string type, content::SpawnTiers spawn) {
        spells.push_back({std::move(id), std::move(type), std::move(spawn)});
    }

    void LootTables::addTurret(std::string id, content::SpawnTiers spawn) {
        turrets.push_back({std::move(id), {}, std::move(spawn)});
    }

    const content::LootTableDefinition* LootTables::findTable(const std::string_view id) const {
        const auto found = tables.find(id);
        return found == tables.end() ? nullptr : &found->second;
    }

    bool LootTables::hasSpell(const std::string_view id) const {
        return std::ranges::contains(spells, id, &Candidate::id);
    }

    bool LootTables::hasTurret(const std::string_view id) const {
        return std::ranges::contains(turrets, id, &Candidate::id);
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

    std::optional<std::string> LootTables::pickSpell(const int tier, const std::string_view type, const LootContext& context,
                                                     engine::utility::Random& random) const {
        return pick(spells, tier, [&](const Candidate& spell) {
            return (type.empty() || spell.type == type) && allowed(context, LootDrop::Kind::Spell, spell.id);
        }, random);
    }

    std::optional<std::string> LootTables::pickTurret(const int tier, const LootContext& context,
                                                      engine::utility::Random& random) const {
        return pick(turrets, tier, [&](const Candidate& turret) {
            return allowed(context, LootDrop::Kind::Turret, turret.id);
        }, random);
    }

    bool LootTables::canGive(const content::LootEntry& entry, const int tier, const LootContext& context,
                             const int depth) const {
        using Kind = content::LootEntry::Kind;
        switch (entry.kind) {
            case Kind::Spell: return hasSpell(entry.id) && allowed(context, LootDrop::Kind::Spell, entry.id);
            case Kind::Turret: return hasTurret(entry.id) && allowed(context, LootDrop::Kind::Turret, entry.id);
            case Kind::Item:
                return (hasSpell(entry.id) && allowed(context, LootDrop::Kind::Spell, entry.id)) ||
                       (hasTurret(entry.id) && allowed(context, LootDrop::Kind::Turret, entry.id));
            case Kind::AnySpell:
                return std::ranges::any_of(spells, [&](const Candidate& spell) {
                    return !spell.spawn.never && (entry.id.empty() || spell.type == entry.id) &&
                           allowed(context, LootDrop::Kind::Spell, spell.id);
                });
            case Kind::AnyTurret:
                return std::ranges::any_of(turrets, [&](const Candidate& turret) {
                    return !turret.spawn.never && allowed(context, LootDrop::Kind::Turret, turret.id);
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
                          engine::utility::Random& random, std::vector<LootDrop>& drops, const int depth) const {
        using Kind = content::LootEntry::Kind;
        switch (entry.kind) {
            case Kind::Spell: drops.push_back({LootDrop::Kind::Spell, entry.id}); return;
            case Kind::Turret: drops.push_back({LootDrop::Kind::Turret, entry.id}); return;
            case Kind::Item:
                if (hasSpell(entry.id) && allowed(context, LootDrop::Kind::Spell, entry.id)) {
                    drops.push_back({LootDrop::Kind::Spell, entry.id});
                } else {
                    drops.push_back({LootDrop::Kind::Turret, entry.id});
                }
                return;
            case Kind::AnySpell:
                if (auto id = pickSpell(tier, entry.id, context, random)) drops.push_back({LootDrop::Kind::Spell, std::move(*id)});
                return;
            case Kind::AnyTurret:
                if (auto id = pickTurret(tier, context, random)) drops.push_back({LootDrop::Kind::Turret, std::move(*id)});
                return;
            case Kind::Scrap:
                drops.push_back({LootDrop::Kind::Scrap, {}, random.integer(entry.scrapLeast, entry.scrapMost)});
                return;
            case Kind::Nothing: return;
            case Kind::Table:
                // the nested table rolls at its own tier, in the same context
                if (const auto* table = findTable(entry.id)) rollInto(*table, context, random, drops, depth + 1);
                return;
        }
    }

    void LootTables::rollInto(const content::LootTableDefinition& table, const LootContext& context,
                              engine::utility::Random& random, std::vector<LootDrop>& drops, const int depth,
                              const std::optional<float> chance) const {
        if (depth > MaxDepth) {
            engine::logging::writeOnce<engine::logging::Level::Warn>(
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
                                           engine::utility::Random& random, const std::optional<float> chance) const {
        std::vector<LootDrop> drops;
        const auto* table = findTable(id);
        if (!table) {
            engine::logging::writeOnce<engine::logging::Level::Warn>("unknown loot table " + std::string(id),
                                                                     "No loot table '{}' (assets/loot)", id);
            return drops;
        }
        rollInto(*table, context, random, drops, 0, chance);
        return drops;
    }
}
