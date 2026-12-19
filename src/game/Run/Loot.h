#ifndef METEORSHIP_LOOT_H
#define METEORSHIP_LOOT_H

// Loot tables (assets/loot/*.json, CUSTOM_ENTITIES.md Loot tables): what an enemy, a rock,
// a cache or the shop gives. A roll first takes the table's `chance`, then picks `rolls`
// of its lines by weight. A line names a spell or turret, asks for "any" spell (of a type)
// or turret, gives scrap or nothing, or rolls another table.
//
// "Any" works like Noita's spawn levels: each spell and turret says at which tiers it
// turns up and how often (SpawnTiers), and the roll picks among those that turn up at its
// tier. The tier comes from what dropped it: the wave for wave enemies and the shop, how
// far out the chunk is for what lies in space. Nothing that isn't available (locked in
// the save file) is ever picked; a line that could give nothing available isn't picked.

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/Core/Random.h"
#include "engine/Core/StringMap.h"
#include "game/Content/Definitions.h"
#include "game/Inventory/ItemKind.h"

namespace ms::run {
    // how many waves (from the first) and chunks (from the start) take loot up a tier
    inline constexpr int WavesPerLootTier = 2;
    inline constexpr int ChunksPerLootTier = 2;

    // the tier of the loot after `wave` waves (1 for the first): 0 for waves 1 and 2, ...
    [[nodiscard]] int lootTierOfWave(int wave);
    // the tier of the loot this many chunks from the start
    [[nodiscard]] int lootTierOfDistance(int distance);

    // an item, or else scrap
    struct LootDrop {
        std::optional<inventory::ItemRef> item;
        int scrap = 0; // what it is worth, without an item
    };

    // where a roll happens
    struct LootContext {
        int wave = 0;      // waves started so far
        int distance = 0;  // chunks from the start
        bool inSpace = false; // dropped by something lying in space (a chunk's), not by a wave
        std::optional<int> tier; // this tier, whatever the table's "tier" says (a script's choice)
        const inventory::ItemFilter* available = nullptr; // what may drop; nullptr: everything
    };

    class LootTables {
        struct Candidate {
            std::string id;
            std::string type; // spells: "projectile", "modifier"...
            content::SpawnTiers spawn;
        };

        engine::core::StringMap<content::LootTableDefinition> tables;
        // what the player can get, by kind: no enemy_only ones
        inventory::PerItemKind<std::vector<Candidate>> items;

        // whether it is one of those, and available
        [[nodiscard]] bool canGet(inventory::ItemKind kind, std::string_view id, const LootContext& context) const;
        void rollInto(const content::LootTableDefinition& table, const LootContext& context,
                      engine::core::Random& random, std::vector<LootDrop>& drops, int depth,
                      std::optional<float> chance = std::nullopt) const;
        // whether the line can give something available at that tier
        [[nodiscard]] bool canGive(const content::LootEntry& entry, int tier, const LootContext& context, int depth) const;
        // adds the line's drop at that tier to drops (a nested table's, rolled)
        void give(const content::LootEntry& entry, int tier, const LootContext& context, engine::core::Random& random,
                  std::vector<LootDrop>& drops, int depth) const;

    public:
        void addTable(content::LootTableDefinition table);
        // type: a spell's ("projectile"...), for lines that ask for one
        void addItem(inventory::ItemRef item, content::SpawnTiers spawn, std::string type = {});

        [[nodiscard]] bool hasTable(std::string_view id) const { return tables.contains(id); }
        // f(const LootTableDefinition&) for every table, in no particular order
        template<typename F>
        void forEachTable(F&& f) const {
            for (const auto& [id, table] : tables) f(table);
        }
        [[nodiscard]] const content::LootTableDefinition* findTable(std::string_view id) const;
        [[nodiscard]] bool hasItem(inventory::ItemKind kind, std::string_view id) const;

        // the tier the table rolls at in this context (its "tier" and "tier_offset")
        [[nodiscard]] int tierOf(const content::LootTableDefinition& table, const LootContext& context) const;

        // What the table gives this time; nothing for an unknown table (logged once).
        // chance: in place of the table's own (an enemy's drop_chance).
        [[nodiscard]] std::vector<LootDrop> roll(std::string_view table, const LootContext& context,
                                                 engine::core::Random& random,
                                                 std::optional<float> chance = std::nullopt) const;

        // One item of that kind (spells: of that type, unless it is empty) that turns up at the
        // tier, picked by its weight there, among the available ones. With none at that tier,
        // the nearest tier below that has one, then above. Nullopt when nothing at all is
        // available.
        [[nodiscard]] std::optional<inventory::ItemRef> pick(inventory::ItemKind kind, std::string_view type, int tier,
                                                             const LootContext& context, engine::core::Random& random) const;
    };
}

#endif //METEORSHIP_LOOT_H
