#include "CustomEntityLoader.h"

#include <boost/json.hpp>
#include <sol/sol.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#include "BTNodes/BTContext.h"
#include "Components/BehaviorTree.h"
#include "Components/Player.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Game.h"
#include "Utility/AssetManager.h"
#include "Utility/DataPath.h"
#include "Utility/Log.h"
#include "Utility/LuaCall.h"
#include "Utility/LuaScripts.h"
#include "Utility/ShapeJson.h"

namespace ms::utility {
    namespace {
        namespace json = boost::json;

        json::object readDefinition(const std::filesystem::path& path) {
            std::ifstream file(path, std::ios::binary);
            if (!file) throw std::runtime_error("Failed to open entity definition: " + path.string());
            std::stringstream contents;
            contents << file.rdbuf();
            try {
                const auto parsed = json::parse(contents.str());
                if (!parsed.is_object()) {
                    throw std::runtime_error("the root must be a JSON object");
                }
                return parsed.as_object();
            } catch (const std::exception& error) {
                throw std::runtime_error("Invalid entity definition '" + path.string() + "': " +
                                         error.what());
            }
        }

        const json::value* find(const json::object& object, const std::string_view key) {
            return object.if_contains(json::string_view(key.data(), key.size()));
        }

        std::vector<std::filesystem::path> definitionFiles(const std::string& category) {
            const std::filesystem::path directory = dataPath("assets/entities") / category;
            if (!std::filesystem::exists(directory)) return {};
            if (!std::filesystem::is_directory(directory)) {
                throw std::runtime_error("Entity definition path is not a directory: " +
                                         directory.string());
            }
            std::vector<std::filesystem::path> files;
            for (const auto& entry : std::filesystem::directory_iterator(directory)) {
                if (entry.is_regular_file() && entry.path().extension() == ".json") {
                    files.push_back(entry.path());
                }
            }
            std::ranges::sort(files);
            return files;
        }

        const json::value& required(const json::object& object, const std::string_view key,
                                   const std::filesystem::path& path) {
            if (const auto* value = find(object, key)) return *value;
            throw std::runtime_error("Missing '" + std::string(key) + "' in " + path.string());
        }

        std::string stringValue(const json::value& value, const std::string& field,
                                const std::filesystem::path& path) {
            if (!value.is_string()) {
                throw std::runtime_error("'" + field + "' must be a string in " + path.string());
            }
            const auto& text = value.as_string();
            return std::string(text.data(), text.size());
        }

        float numberValue(const json::value& value, const std::string& field,
                          const std::filesystem::path& path) {
            if (!value.is_number()) {
                throw std::runtime_error("'" + field + "' must be a number in " + path.string());
            }
            const double number = value.is_double() ? value.as_double()
                : value.is_int64() ? static_cast<double>(value.as_int64())
                : static_cast<double>(value.as_uint64());
            if (!std::isfinite(number) ||
                number < -std::numeric_limits<float>::max() ||
                number > std::numeric_limits<float>::max()) {
                throw std::runtime_error("'" + field + "' must be a finite float in " + path.string());
            }
            return static_cast<float>(number);
        }

        float optionalNumber(const json::object& object, const std::string_view key, float fallback,
                             const std::filesystem::path& path) {
            const auto* value = find(object, key);
            return value ? numberValue(*value, std::string(key), path) : fallback;
        }

        bool optionalBool(const json::object& object, const std::string_view key, bool fallback,
                          const std::filesystem::path& path) {
            const auto* value = find(object, key);
            if (!value) return fallback;
            if (!value->is_bool()) {
                throw std::runtime_error("'" + std::string(key) + "' must be a boolean in " +
                                         path.string());
            }
            return value->as_bool();
        }

        std::size_t nonNegativeIntegerValue(const json::value& value, const std::string& field,
                                            const std::filesystem::path& path) {
            if (value.is_uint64()) {
                if (value.as_uint64() > std::numeric_limits<std::size_t>::max()) {
                    throw std::runtime_error("'" + field + "' is too large in " + path.string());
                }
                return static_cast<std::size_t>(value.as_uint64());
            }
            if (value.is_int64()) {
                const auto number = value.as_int64();
                if (number < 0) {
                    throw std::runtime_error("'" + field + "' must be a non-negative integer in " +
                                             path.string());
                }
                return static_cast<std::size_t>(number);
            }
            if (!value.is_double()) {
                throw std::runtime_error("'" + field + "' must be a non-negative integer in " +
                                         path.string());
            }
            const double number = value.as_double();
            const double exclusiveUpperBound = std::ldexp(
                1.0, std::numeric_limits<std::size_t>::digits);
            if (!std::isfinite(number) || number < 0.0 || std::floor(number) != number ||
                number >= exclusiveUpperBound) {
                throw std::runtime_error("'" + field + "' must be a non-negative integer in " +
                                         path.string());
            }
            return static_cast<std::size_t>(number);
        }

        std::size_t optionalSize(const json::object& object, const std::string_view key,
                                 std::size_t fallback, const std::filesystem::path& path) {
            const auto* value = find(object, key);
            return value ? nonNegativeIntegerValue(*value, std::string(key), path) : fallback;
        }

        // "price": a whole number of scrap, or -1 for "not sold in the shop"
        int shopPrice(const json::object& object, const int fallback, const std::filesystem::path& path) {
            const auto* value = find(object, "price");
            if (!value) return fallback;
            if (value->is_int64() && value->as_int64() == -1) return -1;
            return static_cast<int>(std::min<std::size_t>(nonNegativeIntegerValue(*value, "price", path), 1'000'000));
        }

        const json::object& objectValue(const json::value& value, const std::string& field,
                                        const std::filesystem::path& path) {
            if (!value.is_object()) {
                throw std::runtime_error("'" + field + "' must be an object in " + path.string());
            }
            return value.as_object();
        }

        sf::Sprite spriteFromAsset(Game& game, const json::object& object,
                                  const std::string_view key, const std::filesystem::path& path) {
            const auto& assetName = stringValue(required(object, key, path), std::string(key), path);
            const auto iterator = game.getAssetManager().spriteMap.find(assetName);
            if (iterator == game.getAssetManager().spriteMap.end()) {
                throw std::runtime_error("Unknown sprite asset '" + assetName + "' in " + path.string());
            }
            return iterator->second.sprite;
        }

        inventory::ProjectileStats readSpellStats(const json::object& object,
                                                  const std::filesystem::path& path,
                                                  const std::string& type) {
            inventory::ProjectileStats stats;
            if (const auto* value = object.if_contains("damage")) {
                stats.damage = numberValue(*value, "damage", path);
            }
            if (const auto* value = object.if_contains("speed")) {
                stats.speed = numberValue(*value, "speed", path);
            }
            const bool isProjectile = type == "projectile" || type == "static_projectile" ||
                                      type == "material" || type == "other";
            stats.lifeTime = optionalNumber(object, "life_time", isProjectile ? 5.f : 0.f, path);
            if (const auto* value = object.if_contains("mana_drain")) {
                stats.manaDrain = numberValue(*value, "mana_drain", path);
            }
            if (const auto* value = object.if_contains("cast_delay")) {
                stats.castDelay = numberValue(*value, "cast_delay", path);
            }
            if (const auto* value = object.if_contains("recharge_time")) {
                stats.rechargeTime = numberValue(*value, "recharge_time", path);
            }
            if (const auto* value = object.if_contains("spread_modification")) {
                stats.spreadModification = numberValue(*value, "spread_modification", path);
            }
            if (const auto* value = object.if_contains("radius")) {
                stats.radius = numberValue(*value, "radius", path);
            }
            // "crit_change_bonus" is the old spelling, still read so older files keep working
            if (const auto* value = object.if_contains("crit_chance_bonus")) {
                stats.critChanceBonus = numberValue(*value, "crit_chance_bonus", path);
            } else if (const auto* value = object.if_contains("crit_change_bonus")) {
                stats.critChanceBonus = numberValue(*value, "crit_change_bonus", path);
            }
            if (const auto* value = object.if_contains("uses")) {
                const auto uses = nonNegativeIntegerValue(*value, "uses", path);
                if (uses > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
                    throw std::runtime_error("'uses' is too large in " + path.string());
                }
                stats.uses = static_cast<int>(uses);
            }
            stats.friendlyFire = optionalBool(object, "friendly_fire", false, path);
            stats.Piercing = optionalBool(object, "piercing", false, path);
            stats.Penetrating = optionalBool(object, "penetrating", false, path);
            if (const auto* value = object.if_contains("trigger")) {
                const auto trigger = stringValue(*value, "trigger", path);
                if (trigger == "collision") stats.triggerType = inventory::TriggerType::Collision;
                else if (trigger == "timer") stats.triggerType = inventory::TriggerType::Timer;
                else if (trigger == "expiration") stats.triggerType = inventory::TriggerType::Expiration;
                else if (trigger != "none") {
                    throw std::runtime_error("Unknown spell trigger '" + trigger + "' in " + path.string());
                }
            }
            if (const auto* value = object.if_contains("timer_life_time")) {
                stats.timerLifeTime = numberValue(*value, "timer_life_time", path);
            }
            return stats;
        }

        // a function from the definition's "script" (or the shared globals without one);
        // throws if it isn't defined, so the definition is skipped with a clear message
        scripting::LuaFunctionRef scriptFunction(Game& game, const json::object& definition,
                                                 const std::string& name, const std::string_view kind,
                                                 const std::filesystem::path& path) {
            const auto* script = find(definition, "script");
            auto function = game.luaFunction(script ? stringValue(*script, "script", path) : std::string(),
                                             name);
            if (!function.defined()) {
                throw std::runtime_error("Lua " + std::string(kind) + " function '" + name + "' is not defined" +
                                         (script ? " in " + function.scriptPath() : std::string()) +
                                         " (" + path.string() + ")");
            }
            return function;
        }

        inventory::ProjectileModifierHook makeSpellHooks(Game& game, const json::object& definition,
                                                         const std::filesystem::path& path) {
            inventory::ProjectileModifierHook hooks;
            const auto* behavior = definition.if_contains("behavior");
            if (!behavior) return hooks;
            const auto& functions = objectValue(*behavior, "behavior", path);
            const auto loadFunction = [&game, &path, &functions, &definition](std::string_view key)
                -> std::optional<scripting::LuaFunctionRef> {
                const auto* functionName = find(functions, key);
                if (!functionName) return std::nullopt;
                const auto name = stringValue(*functionName, std::string(key), path);
                return scriptFunction(game, definition, name, "spell behavior", path);
            };
            // A hook that fails is logged once and then switched off until F5 reloads
            // the scripts. The ref's cache is shared, so every projectile copied from
            // this spell sees it, and a reload picks up the new function.
            const auto assign = [&path](auto& hook, std::optional<scripting::LuaFunctionRef> function,
                                        std::string_view hookName) {
                if (!function) return;
                std::string what = "spell hook " + std::string(hookName) + " (" + path.string() + ")";
                hook = [function = std::move(*function), what = std::move(what)](
                           inventory::ModifierContext& context) {
                    auto* call = function.get();
                    if (!call) return;
                    if (!scripting::checkLuaResult((*call)(context), what)) {
                        function.disable();
                        logging::warn("{} disabled after its first error (F5 reloads the scripts)", what);
                    }
                };
            };
            assign(hooks.onInit, loadFunction("on_init"), "on_init");
            assign(hooks.onUpdate, loadFunction("on_update"), "on_update");
            assign(hooks.onCollision, loadFunction("on_collision"), "on_collision");
            assign(hooks.onDeath, loadFunction("on_death"), "on_death");
            return hooks;
        }

        inventory::TurretStats readTurretStats(const json::object& object,
                                               const std::filesystem::path& path) {
            inventory::TurretStats stats;
            stats.shuffle = optionalBool(object, "shuffle", stats.shuffle, path);
            stats.spellsPerCast = optionalSize(object, "spells_per_cast", stats.spellsPerCast, path);
            stats.castDelay = optionalNumber(object, "cast_delay", stats.castDelay, path);
            stats.rechargeTime = optionalNumber(object, "recharge_time", stats.rechargeTime, path);
            stats.manaMax = optionalNumber(object, "mana_max", stats.manaMax, path);
            stats.manaChargeSpeed = optionalNumber(object, "mana_charge_speed", stats.manaChargeSpeed, path);
            stats.capacity = optionalSize(object, "capacity", stats.capacity, path);
            stats.spread = optionalNumber(object, "spread", stats.spread, path);
            stats.speedMultiplier = optionalNumber(object, "speed_multiplier", stats.speedMultiplier, path);
            return stats;
        }

        inventory::FormationType formationType(const std::string& value,
                                               const std::filesystem::path& path) {
            if (value == "spread") return inventory::FormationType::Spread;
            if (value == "bi_directional") return inventory::FormationType::BiDirectional;
            if (value == "tri_directional") return inventory::FormationType::TriDirectional;
            if (value == "above_and_below") return inventory::FormationType::AboveAndBelow;
            if (value == "hexagonal") return inventory::FormationType::Hexagonal;
            if (value == "behind") return inventory::FormationType::Behind;
            if (value == "none") return inventory::FormationType::None;
            throw std::runtime_error("Unknown multicast formation '" + value + "' in " + path.string());
        }

    }

    std::vector<CustomSpellDefinition> CustomEntityLoader::loadSpells() const {
        std::vector<CustomSpellDefinition> definitions;
        std::unordered_set<std::string> ids;
        for (const auto& path : definitionFiles("spells")) try {
            const auto definition = readDefinition(path);
            const auto id = stringValue(required(definition, "id", path), "id", path);
            const auto name = stringValue(required(definition, "name", path), "name", path);
            if (!ids.insert(id).second) throw std::runtime_error("Duplicate spell id: " + id);
            if (const auto* script = definition.if_contains("script")) {
                (void)game.loadLuaScript(stringValue(*script, "script", path));
            }
            const auto type = definition.if_contains("type")
                ? stringValue(*definition.if_contains("type"), "type", path)
                : "projectile";
            const auto& statsObject = objectValue(required(definition, "stats", path), "stats", path);
            auto stats = readSpellStats(statsObject, path, type);

            const auto hooks = makeSpellHooks(game, definition, path);
            inventory::ProjectileType projectile = inventory::Projectile{};
            if (type == "projectile") {
                projectile = inventory::Projectile{stats, hooks};
            } else if (type == "static_projectile") {
                projectile = inventory::StaticProjectile{stats, hooks};
            } else if (type == "modifier") {
                projectile = inventory::ProjectileModifier{hooks, stats};
            } else if (type == "material") {
                projectile = inventory::Material{stats};
            } else if (type == "other") {
                projectile = inventory::Other{stats};
            } else if (type == "multicast") {
                const auto drawCount = optionalSize(definition, "draw", 2, path);
                if (drawCount > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
                    throw std::runtime_error("'draw' is too large in " + path.string());
                }
                const int draw = static_cast<int>(drawCount);
                std::optional<inventory::SpellFormation> formation;
                if (const auto* formationValue = definition.if_contains("formation")) {
                    const auto name = stringValue(*formationValue, "formation", path);
                    formation.emplace(
                        formationType(name, path),
                        optionalNumber(definition, "spread_angle_degrees", 0.f, path));
                }
                projectile = inventory::Multicast{draw, formation, stats};
            } else if (type == "utility") {
                const auto functionName = stringValue(required(definition, "function", path),
                                                      "function", path);
                auto function = scriptFunction(game, definition, functionName, "utility spell", path);
                projectile = inventory::Utility{
                    [function = std::move(function), what = "utility spell '" + functionName + "'"]() {
                        auto* call = function.get();
                        if (call && !scripting::checkLuaResult((*call)(), what)) function.disable();
                    },
                    stats
                };
            } else {
                throw std::runtime_error("Unknown spell type '" + type + "' in " + path.string());
            }

            std::optional<sf::Sprite> icon;
            if (definition.if_contains("icon")) icon = spriteFromAsset(game, definition, "icon", path);
            inventory::Spell spell{name, std::move(projectile), std::move(icon)};
            if (const auto* sprite = definition.if_contains("projectile_sprite")) {
                const auto spriteName = stringValue(*sprite, "projectile_sprite", path);
                const auto iterator = game.getAssetManager().spriteMap.find(spriteName);
                if (iterator == game.getAssetManager().spriteMap.end()) {
                    throw std::runtime_error("Unknown projectile sprite '" + spriteName + "' in " +
                                             path.string());
                }
                spell.setProjectileSprite(iterator->second);
            }
            CustomSpellDefinition result{id, std::move(spell), optionalBool(definition, "enemy_only", false, path)};
            result.price = shopPrice(definition, result.price, path);
            definitions.push_back(std::move(result));
        } catch (const std::exception& error) {
            // one broken file skips that definition instead of aborting the whole load
            logging::error("Skipping {}: {}", path.string(), error.what());
        }
        return definitions;
    }

    std::vector<CustomTurretDefinition> CustomEntityLoader::loadTurrets() const {
        std::vector<CustomTurretDefinition> definitions;
        std::unordered_set<std::string> ids;
        for (const auto& path : definitionFiles("turrets")) try {
            const auto definition = readDefinition(path);
            const auto id = stringValue(required(definition, "id", path), "id", path);
            const auto name = stringValue(required(definition, "name", path), "name", path);
            if (!ids.insert(id).second) throw std::runtime_error("Duplicate turret id: " + id);
            if (const auto* script = definition.if_contains("script")) {
                (void)game.loadLuaScript(stringValue(*script, "script", path));
            }
            const auto& statsObject = objectValue(required(definition, "stats", path), "stats", path);
            const auto stats = readTurretStats(statsObject, path);
            const auto spellSlots = optionalSize(definition, "spell_slots", 0, path);
            std::optional<sf::Sprite> icon;
            if (definition.if_contains("icon")) icon = spriteFromAsset(game, definition, "icon", path);
            inventory::Turret turret{name, std::move(icon), spellSlots, stats};
            if (const auto* mode = definition.if_contains("target_mode")) {
                const auto targetMode = stringValue(*mode, "target_mode", path);
                if (targetMode == "manual") {
                    turret.setTargetMode(inventory::TurretTargetMode::Manual);
                } else if (targetMode != "automatic") {
                    throw std::runtime_error("Unknown turret target mode '" + targetMode + "' in " +
                                             path.string());
                }
            }

            if (const auto* callback = definition.if_contains("on_fire")) {
                const auto functionName = stringValue(*callback, "on_fire", path);
                auto function = scriptFunction(game, definition, functionName, "turret on_fire", path);
                turret.setOnFireHook(
                    [function = std::move(function), what = "turret on_fire '" + functionName + "'"](
                        World& world, ecs::Entity owner, sf::Vector2f origin, float aimAngle) {
                        // on error the turret simply doesn't fire
                        auto* call = function.get();
                        if (!call) return false;
                        const auto result = (*call)(&world, owner, origin, aimAngle);
                        if (!scripting::checkLuaResult(result, what)) {
                            function.disable();
                            return false;
                        }
                        return result.get_type() == sol::type::boolean && result.get<bool>();
                    });
            }

            std::vector<std::string> spellIds;
            if (const auto* value = definition.if_contains("spells")) {
                if (!value->is_array()) {
                    throw std::runtime_error("'spells' must be an array in " + path.string());
                }
                for (const auto& spell : value->as_array()) {
                    spellIds.push_back(stringValue(spell, "spells[]", path));
                }
            }
            CustomTurretDefinition result{id, std::move(turret), std::move(spellIds),
                                          optionalBool(definition, "enemy_only", false, path)};
            if (const auto* sound = definition.if_contains("fire_sound")) {
                result.fireSound = stringValue(*sound, "fire_sound", path);
            }
            result.fireVolume = std::clamp(optionalNumber(definition, "fire_volume", result.fireVolume, path), 0.f, 1.f);
            result.turret.setFireSound(result.fireSound, result.fireVolume);
            result.price = shopPrice(definition, result.price, path);
            definitions.push_back(std::move(result));
        } catch (const std::exception& error) {
            // one broken file skips that definition instead of aborting the whole load
            logging::error("Skipping {}: {}", path.string(), error.what());
        }
        return definitions;
    }

    std::vector<CustomEnemyDefinition> CustomEntityLoader::loadEnemies() const {
        std::vector<CustomEnemyDefinition> definitions;
        std::unordered_set<std::string> ids;
        for (const auto& path : definitionFiles("enemies")) try {
            const auto definition = readDefinition(path);
            const auto id = stringValue(required(definition, "id", path), "id", path);
            const auto name = stringValue(required(definition, "name", path), "name", path);
            const auto sprite = stringValue(required(definition, "sprite", path), "sprite", path);
            if (!ids.insert(id).second) throw std::runtime_error("Duplicate enemy id: " + id);
            const auto behaviorTree = stringValue(required(definition, "behavior_tree", path),
                                                  "behavior_tree", path);
            if (!std::filesystem::is_regular_file(behaviorTree)) {
                throw std::runtime_error("Enemy behavior tree XML does not exist: " + behaviorTree);
            }
            if (!game.getAssetManager().spriteMap.contains(sprite)) {
                throw std::runtime_error("Unknown enemy sprite asset '" + sprite + "' in " + path.string());
            }
            json::object parameters;
            if (const auto* value = find(definition, "parameters")) {
                parameters = objectValue(*value, "parameters", path);
            }
            const float health = optionalNumber(definition, "health", 30.f, path);
            if (health <= 0.f) {
                throw std::runtime_error("'health' must be greater than zero in " + path.string());
            }
            const float drag = optionalNumber(definition, "drag", 0.f, path);
            const float maxAcceleration = optionalNumber(definition, "max_acceleration", 0.f, path);
            if (drag < 0.f || maxAcceleration < 0.f) {
                throw std::runtime_error("'drag' and 'max_acceleration' must not be negative in " + path.string());
            }
            const float contactDamage = optionalNumber(definition, "contact_damage", 10.f, path);
            const auto score = optionalSize(definition, "score", 10, path);
            CustomEnemyDefinition enemy{id, name, sprite, behaviorTree, std::move(parameters), health,
                                        drag, maxAcceleration, contactDamage,
                                        static_cast<int>(std::min<std::size_t>(score, 1'000'000))};
            if (const auto* value = definition.if_contains("turrets")) {
                if (!value->is_array()) {
                    throw std::runtime_error("'turrets' must be an array in " + path.string());
                }
                for (const auto& turret : value->as_array()) {
                    enemy.turrets.push_back(stringValue(turret, "turrets[]", path));
                }
            }
            enemy.fireRange = optionalNumber(definition, "fire_range", enemy.fireRange, path);
            if (const auto* sound = definition.if_contains("death_sound")) {
                enemy.deathSound = stringValue(*sound, "death_sound", path);
            }
            enemy.dropChance = std::clamp(optionalNumber(definition, "drop_chance", 0.f, path), 0.f, 1.f);
            if (const auto* value = definition.if_contains("loot")) {
                if (!value->is_array()) throw std::runtime_error("'loot' must be an array in " + path.string());
                for (const auto& spell : value->as_array()) enemy.loot.push_back(stringValue(spell, "loot[]", path));
            }
            enemy.scrap = static_cast<int>(std::min<std::size_t>(optionalSize(definition, "scrap", 5, path), 1'000'000));
            if (enemy.fireRange < 0.f) {
                throw std::runtime_error("'fire_range' must not be negative in " + path.string());
            }
            enemy.collisionShape = shape_json::readCollisionShape(definition, path.string());
            enemy.hitboxes = shape_json::readHitboxes(definition, path.string());
            definitions.push_back(std::move(enemy));
        } catch (const std::exception& error) {
            // one broken file skips that definition instead of aborting the whole load
            logging::error("Skipping {}: {}", path.string(), error.what());
        }
        return definitions;
    }

    components::BehaviorTree CustomEntityLoader::createEnemyBehaviorTree(
        Game& game, const std::shared_ptr<World>& world, const ecs::Entity entity,
        const std::string& behaviorTree, const boost::json::object& parameters) {
        auto blackboard = BT::Blackboard::create(game.getGlobalBlackboard());
        std::optional<ecs::Entity> playerEntity;
        world->getECS().view<components::Player, components::Transform>().each(
            [&playerEntity](const ecs::Entity& player, const components::Player&,
                            const components::Transform&) {
                if (!playerEntity) playerEntity = player;
            });
        blackboard->set("bt_context", bt_nodes::BTContext{
            .world = world,
            .entity = entity,
            .playerEntity = playerEntity
        });
        blackboard->set("bt_parameters", boost::json::serialize(boost::json::value(parameters)));
        // the file is parsed once; each enemy only builds its own copy of the tree (L11)
        auto tree = game.getBehaviorTreeFactory().createTree(game.getBehaviorTreeId(behaviorTree), blackboard);
        return {
            .BTTree = std::move(tree),
            .blackboard = std::move(blackboard)
        };
    }
}
