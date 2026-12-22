#include "game/Content/DefinitionLoader.h"

#include <algorithm>
#include <concepts>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

#include <sol/sol.hpp>

#include "game/Content/ActionTable.h"
#include "game/Content/Catalog.h"
#include "game/Content/DefinitionJson.h"
#include "game/Content/LoadContext.h"
#include "game/Content/ShapeJson.h"
#include "game/Content/TraitDefinition.h"
#include "engine/ECS/World.h"
#include "game/Items/ItemTypes.h"
#include "game/Saves/AchievementRegistry.h"
#include "game/Ship/Traits.h"
#include "ui/Lua/UiRegistry.h"
#include "game/Lua/Hooks.h"
#include "engine/Scripting/LuaHook.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/Json.h"
#include "engine/Core/Log.h"

namespace ms::content {
    namespace {
        using engine::files::json::readFields;
        using engine::files::json::Reader;
        using engine::scripting::LuaAnswer;
        using engine::scripting::luaHook;

        // assets/entities/<category>, where the entity definitions are
        std::filesystem::path entityFolder(const std::string_view category) {
            return engine::files::dataPath("assets/entities") / category;
        }

        std::vector<std::filesystem::path> definitionFiles(const std::filesystem::path& directory) {
            if (!std::filesystem::exists(directory)) return {};
            if (!std::filesystem::is_directory(directory)) {
                throw std::runtime_error("Definition path is not a directory: " + directory.string());
            }
            std::vector<std::filesystem::path> files;
            for (const auto& entry : std::filesystem::directory_iterator(directory)) {
                if (entry.is_regular_file() && entry.path().extension() == ".json") files.push_back(entry.path());
            }
            std::ranges::sort(files);
            return files;
        }

        // Loads every definition file in the folder with read(reader). A file that fails
        // (or repeats an id) is logged and skipped instead of aborting the load.
        template<typename Definition, typename Read>
        std::vector<Definition> loadAll(const std::filesystem::path& directory, Read&& read) {
            std::vector<Definition> definitions;
            std::unordered_set<std::string> ids;
            for (const auto& path : definitionFiles(directory)) try {
                const auto object = engine::files::json::readObjectFile(path, "entity definition");
                const Reader reader(object, path.string());
                Definition definition = read(reader);
                if (!ids.insert(definition.id).second) reader.fail("duplicate id '" + definition.id + "'");
                definitions.push_back(std::move(definition));
            } catch (const std::exception& error) {
                engine::log::error("Skipping {}: {}", path.string(), error.what());
            }
            return definitions;
        }

        // what every item's file says, whatever kind it is
        ItemDefinition itemDefinition(const Reader& definition, const int defaultPrice) {
            auto item = readFields(definition, ItemDefinition{.price = defaultPrice});
            if (item.price < -1) definition.fail("'price' must be -1 (not sold) or more");
            item.price = std::min(item.price, MaxAmount);
            return item;
        }

        // one item's file, whatever its kind
        template<inventory::ItemClass T>
        items::DefinitionOf<T> itemOfKind(const Reader& file, const LoadContext& context) {
            context.loadScript(file);
            return items::ItemType<T>::read(file, itemDefinition(file, items::ItemType<T>::info.price), context);
        }

        // an enemy's "behavior": on_spawn / on_death / on_contact from its "script"; null without any
        std::shared_ptr<const enemies::EnemyHooks> enemyHooks(const LoadContext& context, const Reader& definition) {
            if (!definition.has("behavior")) return nullptr;
            const auto behavior = definition.child("behavior");
            auto hooks = std::make_shared<enemies::EnemyHooks>();
            for (const auto& [key, slot] : enemies::EnemyHooks::slots) {
                const auto name = behavior.optional<std::string>(key);
                if (!name) continue;
                // a hook that fails is switched off until F5, for every enemy of this kind
                (*hooks).*slot = luaHook(context.function(definition, *name, "enemy behavior"),
                                         "enemy hook " + std::string(key) + " (" + definition.where() + ")");
            }
            return hooks;
        }

        // "behavior": { "on_damage": name } of an enemy or the ship, as an OnDamage hook:
        // the function may return the damage to take instead. Empty without one.
        std::function<void(combat::DamageContext&)> damageHook(const LoadContext& context, const Reader& definition) {
            if (!definition.has("behavior")) return {};
            const auto name = definition.child("behavior").optional<std::string>("on_damage");
            if (!name) return {};
            return lua::damageHook(context.function(definition, *name, "on_damage"),
                                   "on_damage '" + *name + "' (" + definition.where() + ")");
        }

        // A ship's or an enemy's file: its fields, and the outline every craft has.
        template<std::derived_from<CraftDefinition> Craft>
        Craft craftDefinition(const Reader& definition) {
            auto craft = readFields<Craft>(definition);
            auto shape = shape_json::readShape(definition);
            craft.collisionShape = std::move(shape.outline);
            craft.hitboxes = std::move(shape.hitboxes);
            if (craft.light && craft.light->radius <= 0.f) craft.light.reset(); // "light": false
            return craft;
        }

        // the file of something picked by how far out it is
        template<std::derived_from<PickedByDistance> Picked>
        Picked pickedByDistance(const Reader& definition) {
            auto picked = readFields<Picked>(definition);
            if (picked.maxDistance < -1) definition.fail("'max_distance' must be -1 (no limit) or more");
            if (picked.maxDistance >= 0 && picked.maxDistance < picked.minDistance) {
                definition.fail("'max_distance' is less than 'min_distance'");
            }
            return picked;
        }
    }

    void DefinitionLoader::loadItems(Catalog& catalog) const {
        inventory::ItemTypes::forEach([&]<typename T>() {
            auto definitions = loadAll<items::DefinitionOf<T>>(
                entityFolder(inventory::pluralOf(inventory::kindOf<T>)),
                [this](const Reader& file) { return itemOfKind<T>(file, context); });
            for (auto& definition : definitions) catalog.add(std::move(definition));
        });
    }

    void DefinitionLoader::loadItem(Catalog& catalog, const inventory::ItemKind kind, const Reader& file) const {
        items::forKind(kind, [&]<typename T>() { catalog.add(itemOfKind<T>(file, context)); });
    }

    std::vector<EnemyDefinition> DefinitionLoader::loadEnemies() const {
        return loadAll<EnemyDefinition>(entityFolder("enemies"), [this](const Reader& definition) {
            context.loadScript(definition);
            auto enemy = craftDefinition<EnemyDefinition>(definition);
            (void)definition.requiredValue("sprite");
            if (!std::filesystem::is_regular_file(engine::files::modDataPath(enemy.behaviorTree))) {
                definition.fail("behavior tree XML does not exist: " + enemy.behaviorTree);
            }
            if (!context.assets.findSprite(enemy.sprite)) definition.fail("unknown enemy sprite asset '" + enemy.sprite + "'");
            // "loot": a table's id, or a list of items' ids
            if (const auto* loot = definition.find("loot"); loot && loot->is_string()) {
                enemy.lootTable = definition.required<std::string>("loot");
            } else if (loot) {
                enemy.loot = definition.required<std::vector<std::string>>("loot");
            }
            enemy.effects = context.effects(definition);
            // the death sound moved into the "death" effects (actions.json, or the enemy's own)
            if (definition.has("death_sound")) {
                engine::log::warn("{}: 'death_sound' is no longer read; put {{ \"sound\": \"...\" }} in its "
                              "\"effects\": {{ \"death\": [...] }} instead (see SHADERS.md)",
                              definition.where());
            }
            enemy.hooks = enemyHooks(context, definition);
            enemy.onDamage = damageHook(context, definition);
            if (const auto whenFar = definition.optional<std::string>("when_far")) {
                if (*whenFar != "return" && *whenFar != "remove") {
                    definition.fail("'when_far' must be \"return\" or \"remove\"");
                }
                enemy.removeWhenFar = *whenFar == "remove";
            }
            return enemy;
        });
    }

    namespace {
        ShipDefinition shipDefinition(const Reader& ship) {
            auto result = craftDefinition<ShipDefinition>(ship);
            result.handling = readFields<ship::Player>(ship);
            for (const auto& mount : ship.required<std::vector<engine::files::json::Object>>("turret_mounts")) {
                const Reader point(mount, ship.where());
                result.turretMounts.emplace_back(point.required<float>("x"), point.required<float>("y"));
            }
            return result;
        }
    }

    ShipDefinition readShip(const std::filesystem::path& path) {
        const auto object = engine::files::json::readObjectFile(path, "ship layout");
        return shipDefinition(Reader(object, path.string()));
    }

    ShipDefinition DefinitionLoader::loadShip(const std::filesystem::path& path, const std::size_t mountCount) const {
        const auto object = engine::files::json::readObjectFile(path, "ship layout");
        const Reader ship(object, path.string());
        auto result = shipDefinition(ship);
        if (result.turretMounts.size() < mountCount) ship.fail("the ship needs at least one hardpoint per turret mount");

        // The Lua parts. A broken script, controller or "lua" effect is logged and left
        // out instead of failing the file: there is no run without a ship, and the
        // built-in handling and default effects keep it playable while you fix it (F5).
        const auto luaPart = [&ship](const std::string_view what, const auto& load) {
            try {
                load();
            } catch (const std::exception& error) {
                engine::log::error("{}; the ship goes without its {}", error.what(), what);
            }
        };
        luaPart("script", [&] { context.loadScript(ship); });
        luaPart("effects", [&] { result.effects = context.effects(ship); });
        luaPart("on_damage", [&] { result.onDamage = damageHook(context, ship); });
        if (const auto name = ship.optional<std::string>("controller")) {
            luaPart("controller", [&] {
                // a call that fails leaves the flying to the built-in handling
                result.handling.controller =
                    luaHook(context.function(ship, *name, "ship controller"),
                            "ship controller '" + *name + "' (" + ship.where() + ")", &LuaAnswer::ran);
            });
        }
        return result;
    }

    std::vector<ShapePower> DefinitionLoader::loadShapePowers() const {
        std::set<std::pair<inventory::RelicOrigin, int>> known;
        auto powers = loadAll<ShapePower>(engine::files::dataPath("assets/reactor"), [&](const Reader& definition) {
            context.loadScript(definition);
            auto power = readFields<ShapePower>(definition);
            if (power.corners < 3) definition.fail("'corners' must be 3 or more");
            checkDescription(definition, power.description);
            power.trait = readTrait(definition, context);
            if (!power.trait) power.trait = std::make_shared<const ship::Trait>();
            if (!known.emplace(power.origin, power.corners).second) definition.fail("there is a power for that shape already");
            return power;
        });
        std::ranges::sort(powers, {}, [](const ShapePower& power) { return std::pair(power.origin, power.corners); });
        return powers;
    }

    std::vector<LootTableDefinition> DefinitionLoader::loadLootTables() const {
        return loadAll<LootTableDefinition>(engine::files::dataPath("assets/loot"), [](const Reader& definition) {
            auto table = readFields<LootTableDefinition>(definition);
            if (const auto* tier = definition.find("tier"); tier && tier->is_number()) {
                table.tier = LootTier::Fixed;
                table.fixedTier = std::clamp(definition.required<int>("tier"), 0, MaxLootTier);
            } else if (tier) {
                const auto mode = definition.required<std::string>("tier");
                if (mode == "source") table.tier = LootTier::Source;
                else if (mode == "wave") table.tier = LootTier::Wave;
                else if (mode == "distance") table.tier = LootTier::Distance;
                else if (mode == "highest") table.tier = LootTier::Highest;
                else definition.fail("'tier' must be \"source\", \"wave\", \"distance\", \"highest\" or a number");
            }

            for (const auto& object : definition.required<std::vector<engine::files::json::Object>>("entries")) {
                const Reader line(object, definition.where());
                LootEntry entry{.weight = line.nonNegative("weight", 1.f)};
                int kinds = 0;
                for (const auto item : inventory::AllItemKinds) {
                    if (!line.has(inventory::nameOf(item))) continue;
                    ++kinds;
                    entry.kind = LootEntry::Kind::Item;
                    entry.item = item;
                    entry.id = line.required<std::string>(inventory::nameOf(item));
                }
                if (line.has("any")) {
                    ++kinds;
                    const auto item = inventory::itemKindNamed(line.required<std::string>("any"));
                    if (!item) line.fail("'any' must be " + inventory::itemKindList("\""));
                    entry.kind = LootEntry::Kind::Any;
                    entry.item = *item;
                    // "type", of a kind whose files have one (a spell's)
                    items::forKind(*item, [&]<typename T>() {
                        if constexpr (items::HasTypes<T>) {
                            using Types = typename items::ItemType<T>::Types;
                            entry.type = line.get<std::string>("type", {});
                            if (!entry.type.empty() && !engine::core::enumFromName<Types>(entry.type)) {
                                line.fail("unknown " + std::string(inventory::nameOf(*item)) + " type '" + entry.type + "' (" +
                                          engine::core::enumNameList<Types>() + ")");
                            }
                        }
                    });
                }
                if (line.has("scrap")) {
                    ++kinds;
                    entry.kind = LootEntry::Kind::Scrap;
                    if (const auto* amount = line.find("scrap"); amount && amount->is_array()) {
                        const auto range = line.required<std::vector<int>>("scrap");
                        if (range.size() != 2) line.fail("'scrap' must be an amount or [least, most]");
                        entry.scrapLeast = range[0];
                        entry.scrapMost = range[1];
                    } else {
                        entry.scrapLeast = entry.scrapMost = line.required<int>("scrap");
                    }
                    if (entry.scrapLeast <= 0 || entry.scrapMost < entry.scrapLeast) {
                        line.fail("'scrap' must be above 0, the most no less than the least");
                    }
                    entry.scrapMost = std::min(entry.scrapMost, MaxAmount);
                }
                if (line.has("nothing")) {
                    ++kinds;
                    entry.kind = LootEntry::Kind::Nothing;
                }
                if (line.has("table")) {
                    ++kinds;
                    entry.kind = LootEntry::Kind::Table;
                    entry.id = line.required<std::string>("table");
                    if (entry.id == table.id) line.fail("a table can't name itself");
                }
                if (kinds != 1) {
                    line.fail("each entry is exactly one of " + inventory::itemKindList("\"", ", ") + ", \"any\", \"scrap\", \"nothing\" or \"table\"");
                }
                table.entries.push_back(std::move(entry));
            }
            if (table.entries.empty()) definition.fail("'entries' is empty");
            return table;
        });
    }

    std::vector<ChunkGeneratorDefinition> DefinitionLoader::loadChunkGenerators() const {
        return loadAll<ChunkGeneratorDefinition>(engine::files::dataPath("assets/chunks"), [this](const Reader& definition) {
            context.loadScript(definition);
            auto generator = pickedByDistance<ChunkGeneratorDefinition>(definition);
            if (!generator.generate.empty()) (void)context.function(definition, generator.generate, "chunk generator");
            return generator;
        });
    }

    namespace {
        // runs every .lua file in the folder (relative to the data folder), in name order,
        // each once; a script that fails is logged and skipped
        void runScriptFolder(engine::scripting::ScriptManager& scripts, const std::string_view folder) {
            const auto directory = engine::files::dataPath(folder);
            std::vector<std::filesystem::path> files;
            if (std::filesystem::is_directory(directory)) {
                for (const auto& entry : std::filesystem::directory_iterator(directory)) {
                    if (entry.is_regular_file() && entry.path().extension() == ".lua") files.push_back(entry.path());
                }
            }
            std::ranges::sort(files);
            for (const auto& file : files) {
                const std::string path = std::string(folder) + "/" + file.filename().string();
                try {
                    (void)scripts.load(path);
                } catch (const std::exception& error) {
                    engine::log::error("Skipping {}: {}", path, error.what());
                }
            }
        }
    }

    std::vector<std::string> DefinitionLoader::loadPilots() const {
        runScriptFolder(context.scripts, "scripts/lua/pilots");
        std::vector<std::string> ids;
        const sol::optional<sol::table> order = context.scripts.state()["pilots"]["order"];
        if (order) {
            for (std::size_t index = 1; index <= order->size(); ++index) {
                const sol::object id = (*order)[index];
                if (id.get_type() == sol::type::string) ids.push_back(id.as<std::string>());
            }
        }
        return ids;
    }

    void DefinitionLoader::loadUnlockRules() const { runScriptFolder(context.scripts, "scripts/lua/unlocks"); }

    void DefinitionLoader::loadAchievements() const {
        saves::installAchievementRegistry(context.scripts.state());
        runScriptFolder(context.scripts, "scripts/lua/achievements");
    }

    void DefinitionLoader::loadScreens() const {
        ui::lua::installUiRegistry(context.scripts.state());
        runScriptFolder(context.scripts, "scripts/lua/ui");
    }

    std::vector<std::string> DefinitionLoader::loadBodies() const {
        runScriptFolder(context.scripts, "scripts/lua/bodies");
        std::vector<std::string> ids;
        const sol::optional<sol::table> kinds = context.scripts.state()["bodies"]["kinds"];
        if (kinds) {
            for (const auto& [id, kind] : *kinds) {
                if (id.get_type() == sol::type::string) ids.push_back(id.as<std::string>());
            }
        }
        std::ranges::sort(ids);
        return ids;
    }

    std::vector<StructureDefinition> DefinitionLoader::loadStructures() const {
        return loadAll<StructureDefinition>(engine::files::dataPath("assets/structures"), [this](const Reader& definition) {
            context.loadScript(definition);
            auto structure = pickedByDistance<StructureDefinition>(definition);
            if (!structure.plan.empty()) (void)context.function(definition, structure.plan, "structure plan");
            return structure;
        });
    }
}
