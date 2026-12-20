#include "game/Content/DefinitionLoader.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

#include <sol/sol.hpp>
#include <SFML/Graphics/Image.hpp>

#include "game/Content/ActionTable.h"
#include "game/Content/DefinitionJson.h"
#include "game/Content/ShapeJson.h"
#include "engine/ECS/World.h"
#include "game/Saves/AchievementRegistry.h"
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

        // The colour of a sprite's bright pixels at full brightness, for a projectile's
        // automatic light (so a blue bolt lights things blue).
        sf::Color brightColor(const sf::Sprite& sprite) {
            const auto image = sprite.getTexture().copyToImage();
            const auto rect = sprite.getTextureRect();
            double red = 0.0, green = 0.0, blue = 0.0, weight = 0.0;
            for (int y = rect.position.y; y < rect.position.y + rect.size.y; ++y) {
                for (int x = rect.position.x; x < rect.position.x + rect.size.x; ++x) {
                    if (x < 0 || y < 0 || x >= static_cast<int>(image.getSize().x) ||
                        y >= static_cast<int>(image.getSize().y)) {
                        continue;
                    }
                    const sf::Color pixel = image.getPixel({static_cast<unsigned>(x), static_cast<unsigned>(y)});
                    const double peak = std::max({pixel.r, pixel.g, pixel.b}) / 255.0;
                    const double w = pixel.a / 255.0 * peak * peak; // bright pixels decide
                    red += pixel.r * w;
                    green += pixel.g * w;
                    blue += pixel.b * w;
                    weight += w;
                }
            }
            if (weight <= 0.0) return sf::Color(255, 220, 170);
            const double top = std::max({red, green, blue});
            const auto channel = [top](const double value) { return static_cast<std::uint8_t>(value / top * 255.0); };
            return {channel(red), channel(green), channel(blue)};
        }

        // "light": an object, false, or (missing) a soft light in the sprite's colour
        std::optional<engine::graphics::Light> projectileLight(const Reader& definition, const inventory::Spell& spell) {
            if (auto light = definition.optional<engine::graphics::Light>("light")) {
                if (light->radius <= 0.f) return std::nullopt;
                return light;
            }
            const sf::Sprite* sprite = spell.getProjectileSprite() ? &spell.getProjectileSprite()->sprite
                                                                  : spell.getIcon();
            if (!sprite) return std::nullopt;
            return engine::graphics::Light{.color = brightColor(*sprite), .intensity = 0.8f, .radius = 80.f};
        }

        // "effects": its "lua" entries look in the definition's "script" unless they name another
        std::shared_ptr<const ActionTable> optionalEffects(engine::scripting::ScriptManager& scripts, const Reader& definition) {
            if (!definition.has("effects")) return nullptr;
            return parseActionTable(definition.child("effects"),
                                    {.manager = &scripts, .defaultScript = definition.get<std::string>("script", {})});
        }

        // "type" in a spell file
        enum class SpellKind { Projectile, StaticProjectile, Modifier, Material, Other, Multicast, Utility };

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

        const engine::graphics::AnimatedSprite& spriteAsset(const engine::assets::AssetManager& assets, const Reader& definition,
                                                   const std::string_view key) {
            const auto name = definition.required<std::string>(key);
            if (const auto* sprite = assets.findSprite(name)) return *sprite;
            definition.fail("unknown sprite asset '" + name + "' in '" + std::string(key) + "'");
        }

        std::optional<sf::Sprite> optionalIcon(const engine::assets::AssetManager& assets, const Reader& definition) {
            if (!definition.has("icon")) return std::nullopt;
            return spriteAsset(assets, definition, "icon").sprite;
        }

        // draws a sprite from a turret's stats for turrets without an "icon"
        constexpr std::string_view TurretLookScript = "scripts/lua/turrets/look.lua";

        // a float stat as the number its JSON wrote: 0.45f would reach Lua as 0.4499999881,
        // and a look's "under 0.45" would then go the other way
        double asWritten(const float value) {
            char text[32];
            const auto written = std::to_chars(text, text + sizeof text, value);
            double result = value;
            (void)std::from_chars(text, written.ptr, result);
            return result;
        }

        // The sprite the look script's draw_turret(id, stats) returns for this turret, added
        // as "Turret-<id>". nullopt (and logged) when the script is missing or fails; the
        // turret then has no icon. Each turret is tried, so one bad one doesn't stop the rest.
        std::optional<sf::Sprite> drawnTurretIcon(engine::scripting::ScriptManager& scripts,
                                                  engine::assets::AssetManager& assets, const std::string& id,
                                                  const inventory::TurretStats& stats) {
            const std::string what = "draw_turret for turret '" + id + "'";
            try {
                const auto draw = scripts.function(std::string(TurretLookScript), "draw_turret");
                auto* function = draw.get();
                if (function == nullptr) {
                    engine::log::writeOnce<engine::log::Level::Error>(
                        "draw_turret missing", "{} does not define draw_turret; turrets without an icon have none",
                        TurretLookScript);
                    return std::nullopt;
                }
                const sol::table table = scripts.state().create_table_with(
                    "shuffle", stats.shuffle,
                    "spells_per_cast", stats.spellsPerCast,
                    "cast_delay", asWritten(stats.castDelay),
                    "recharge_time", asWritten(stats.rechargeTime),
                    "mana_max", asWritten(stats.manaMax),
                    "mana_charge_speed", asWritten(stats.manaChargeSpeed),
                    "capacity", stats.capacity,
                    "spread", asWritten(stats.spread),
                    "speed_multiplier", asWritten(stats.speedMultiplier));
                const auto answer = engine::scripting::callLua(*function, what, id, table);
                if (!answer.ran()) return std::nullopt;
                const auto image = answer.as<sf::Image>();
                if (!image) {
                    engine::log::error("Lua {} must return an sf.Image", what);
                    return std::nullopt;
                }
                return assets.addSprite("Turret-" + id, *image).sprite;
            } catch (const std::exception& error) {
                engine::log::writeOnce<engine::log::Level::Error>(
                    "turret look " + id, "Lua {} failed: {}", what, error.what());
                return std::nullopt;
            }
        }

        // runs the definition's "script" (if any) so its functions can be found
        void loadScript(engine::scripting::ScriptManager& scripts, const Reader& definition) {
            if (const auto script = definition.optional<std::string>("script")) (void)scripts.load(*script);
        }

        // a function from the definition's "script" (or the shared globals without one);
        // throws if it isn't defined, so the definition is skipped with a clear message
        engine::scripting::LuaFunctionRef scriptFunction(engine::scripting::ScriptManager& scripts, const Reader& definition,
                                                 const std::string& name, const std::string_view kind) {
            const auto script = definition.get<std::string>("script", {});
            auto function = scripts.function(script, name);
            if (!function.defined()) {
                definition.fail("Lua " + std::string(kind) + " function '" + name + "' is not defined" +
                                (script.empty() ? std::string() : " in " + function.scriptPath()));
            }
            return function;
        }

        inventory::ProjectileModifierHook spellHooks(engine::scripting::ScriptManager& scripts, const Reader& definition) {
            inventory::ProjectileModifierHook hooks;
            if (!definition.has("behavior")) return hooks;
            const auto behavior = definition.child("behavior");
            for (const auto& [key, slot] : inventory::ProjectileModifierHook::slots) {
                const auto name = behavior.optional<std::string>(key);
                if (!name) continue;
                // a hook that fails is switched off until F5, for every projectile of this spell
                hooks.*slot = lua::spellHook(slot, scriptFunction(scripts, definition, *name, "spell behavior"),
                                             "spell hook " + std::string(key) + " (" + definition.where() + ")");
            }
            return hooks;
        }

        // an enemy's "behavior": on_spawn / on_death / on_contact from its "script"; null without any
        std::shared_ptr<const enemies::EnemyHooks> enemyHooks(engine::scripting::ScriptManager& scripts,
                                                                  const Reader& definition) {
            if (!definition.has("behavior")) return nullptr;
            const auto behavior = definition.child("behavior");
            auto hooks = std::make_shared<enemies::EnemyHooks>();
            for (const auto& [key, slot] : enemies::EnemyHooks::slots) {
                const auto name = behavior.optional<std::string>(key);
                if (!name) continue;
                // a hook that fails is switched off until F5, for every enemy of this kind
                (*hooks).*slot = luaHook(scriptFunction(scripts, definition, *name, "enemy behavior"),
                                         "enemy hook " + std::string(key) + " (" + definition.where() + ")");
            }
            return hooks;
        }

        // "behavior": { "on_damage": name } of an enemy or the ship, as an OnDamage hook:
        // the function may return the damage to take instead. Empty without one.
        std::function<void(combat::DamageContext&)> damageHook(engine::scripting::ScriptManager& scripts,
                                                                  const Reader& definition) {
            if (!definition.has("behavior")) return {};
            const auto name = definition.child("behavior").optional<std::string>("on_damage");
            if (!name) return {};
            return lua::damageHook(scriptFunction(scripts, definition, *name, "on_damage"),
                                   "on_damage '" + *name + "' (" + definition.where() + ")");
        }

        // What a turret's "target" function returned: an entity (aim at it), an
        // sf.Vector2f (aim there) or nil (no target: hold fire). Anything else is logged
        // once and counts as no answer, as a failed call does: the nearest enemy is used.
        std::optional<inventory::TurretTarget> turretTargetAnswer(const LuaAnswer& answer) {
            if (!answer.ran()) return std::nullopt;
            if (answer.nothing()) return inventory::TurretTarget{};
            if (const auto entity = answer.as<engine::ecs::Entity>()) return inventory::TurretTarget{.entity = *entity};
            if (const auto point = answer.as<sf::Vector2f>()) return inventory::TurretTarget{.point = *point};
            answer.mustReturn("an entity, an sf.Vector2f or nil");
            return std::nullopt;
        }

        // A ship's or an enemy's file: its fields, and the outline every craft has.
        template<std::derived_from<CraftDefinition> Craft>
        Craft craftDefinition(const Reader& definition) {
            auto craft = readFields<Craft>(definition);
            craft.collisionShape = shape_json::readCollisionShape(definition.object(), definition.where());
            craft.hitboxes = shape_json::readHitboxes(definition.object(), definition.where());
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

        // What a "formation" function returned: a list of `count` angles in radians. Anything
        // else is logged once and counts as no answer, as a failed call does.
        std::optional<std::vector<float>> formationAnswer(const LuaAnswer& answer, const std::size_t count) {
            if (!answer.ran()) return std::nullopt;
            if (answer.type() == sol::type::table) {
                std::vector<float> angles;
                const auto list = answer.as<sol::table>().value();
                for (std::size_t index = 1; index <= list.size(); ++index) {
                    const sol::optional<double> angle = list[index];
                    if (!angle || !std::isfinite(*angle)) break;
                    angles.push_back(static_cast<float>(*angle));
                }
                if (angles.size() == count) return angles;
            }
            answer.mustReturn("a list of " + std::to_string(count) + " angles (radians)");
            return std::nullopt;
        }

        // A multicast's "formation" naming a Lua function: (count, base_angle) -> the angles.
        // Without a usable answer the shots go straight; an error switches it off until F5.
        inventory::SpellFormation luaFormation(engine::scripting::ScriptManager& scripts, const Reader& definition,
                                               const std::string& name) {
            return inventory::SpellFormation{luaHook(
                scriptFunction(scripts, definition, name, "formation"), "formation '" + name + "' (" + definition.where() + ")",
                [](const LuaAnswer& answer, const std::size_t count, float) { return formationAnswer(answer, count); })};
        }

        inventory::ProjectileStats spellStats(const Reader& definition, const bool makesProjectile) {
            // a projectile always has a speed, so a speed modifier adds to it (B9)
            auto stats = readFields(definition, inventory::ProjectileStats{
                .speed = makesProjectile ? std::optional(inventory::DefaultProjectileSpeed) : std::nullopt,
                .lifeTime = makesProjectile ? 5.f : 0.f});
            // "crit_change_bonus" is the old spelling, still read so older files keep working
            if (!stats.critChanceBonus) stats.critChanceBonus = definition.optional<float>("crit_change_bonus");
            return stats;
        }

        inventory::ProjectileType spellKind(engine::scripting::ScriptManager& scripts, const Reader& definition,
                                            const SpellKind kind, inventory::ProjectileStats stats) {
            switch (kind) {
                case SpellKind::Projectile:
                    return inventory::Projectile{std::move(stats), spellHooks(scripts, definition)};
                case SpellKind::StaticProjectile:
                    return inventory::StaticProjectile{std::move(stats), spellHooks(scripts, definition)};
                case SpellKind::Modifier:
                    return inventory::ProjectileModifier{spellHooks(scripts, definition), std::move(stats)};
                case SpellKind::Material:
                    return inventory::Material{std::move(stats)};
                case SpellKind::Other: {
                    // "adds_trigger": Add Trigger and its kin (Payload::addTrigger)
                    const auto addsTrigger = definition.optional<inventory::TriggerType>("adds_trigger");
                    if (addsTrigger == inventory::TriggerType::None) definition.fail("'adds_trigger' can't be none");
                    if (addsTrigger == inventory::TriggerType::Timer && !stats.timerLifeTime) {
                        definition.fail("'adds_trigger': \"timer\" needs a 'timer_life_time' stat");
                    }
                    return inventory::Other{std::move(stats), addsTrigger};
                }
                case SpellKind::Multicast: {
                    const int draw = definition.nonNegative("draw", 2);
                    std::optional<inventory::SpellFormation> formation;
                    if (const auto name = definition.optional<std::string>("formation")) {
                        // a built-in layout ("spread", "hexagonal"...), or else a Lua function
                        // from the spell's script (B5)
                        if (const auto type = engine::core::enumFromName<inventory::FormationType>(*name)) {
                            formation.emplace(*type, definition.get("spread_angle_degrees", 0.f));
                        } else {
                            formation.emplace(luaFormation(scripts, definition, *name));
                        }
                    }
                    return inventory::Multicast{draw, formation, std::move(stats)};
                }
                case SpellKind::Utility: {
                    // runs on every cast with a CastContext (world, owner, origin, aim_angle);
                    // switched off after its first error until F5, like spell hooks
                    const auto name = definition.required<std::string>("function");
                    return inventory::Utility{luaHook(scriptFunction(scripts, definition, name, "utility spell"),
                                                      "utility spell '" + name + "' (" + definition.where() + ")"),
                                              std::move(stats)};
                }
            }
            definition.fail("unknown spell kind");
        }
    }

    std::vector<SpellDefinition> DefinitionLoader::loadSpells() const {
        return loadAll<SpellDefinition>(entityFolder("spells"), [this](const Reader& definition) {
            loadScript(scripts, definition);
            const auto kind = definition.get("type", SpellKind::Projectile);
            // an "other" that adds a trigger fires the next spell's projectile, not its own
            const bool makesProjectile = kind == SpellKind::Projectile || kind == SpellKind::StaticProjectile ||
                                         kind == SpellKind::Material ||
                                         (kind == SpellKind::Other && !definition.has("adds_trigger"));
            auto stats = spellStats(definition.child("stats"), makesProjectile);

            inventory::Spell spell{definition.required<std::string>("name"),
                                   spellKind(scripts, definition, kind, std::move(stats)),
                                   optionalIcon(assets, definition)};
            if (definition.has("projectile_sprite")) {
                spell.setProjectileSprite(spriteAsset(assets, definition, "projectile_sprite"));
            }
            spell.setDescription(definition.get<std::string>("description", {}));
            spell.setProjectileGlow(std::max(0.f, definition.get("glow", 3.5f)));
            if (const auto size = definition.optional<sf::Vector2f>("hitbox")) {
                if (!(size->x > 0.f) || !(size->y > 0.f)) definition.fail("'hitbox' must be [width, height] above 0");
                spell.setProjectileSize(*size);
            }
            if (makesProjectile) spell.setProjectileLight(projectileLight(definition, spell));
            spell.setEffects(optionalEffects(scripts, definition));
            return SpellDefinition{itemDefinition(definition, SpellDefinition::DefaultPrice), engine::core::enumName(kind),
                                   std::move(spell)};
        });
    }

    std::vector<TurretDefinition> DefinitionLoader::loadTurrets() const {
        return loadAll<TurretDefinition>(entityFolder("turrets"), [this](const Reader& definition) {
            loadScript(scripts, definition);
            if (definition.has("spell_slots")) definition.fail("'spell_slots' was removed; set 'stats.capacity' instead");
            const auto stats = readFields<inventory::TurretStats>(definition.child("stats"));
            const auto id = definition.required<std::string>("id");
            auto icon = definition.has("icon") ? optionalIcon(assets, definition)
                                               : drawnTurretIcon(scripts, assets, id, stats);
            inventory::Turret turret{definition.required<std::string>("name"), std::move(icon), stats};
            turret.setDescription(definition.get<std::string>("description", {}));
            turret.setTargetMode(definition.get("target_mode", inventory::TurretTargetMode::Automatic));
            turret.setEffects(optionalEffects(scripts, definition));
            turret.setFireSound(definition.get<std::string>("fire_sound", "shoot"),
                                std::clamp(definition.get("fire_volume", 0.4f), 0.f, 1.f));

            if (const auto name = definition.optional<std::string>("on_fire")) {
                // the turret fires only when the function returns true; on error it doesn't
                turret.setOnFireHook(luaHook(scriptFunction(scripts, definition, *name, "turret on_fire"),
                                             "turret on_fire '" + *name + "'", &LuaAnswer::isTrue));
            }
            if (const auto name = definition.optional<std::string>("spread_function")) {
                // where each shot goes (radians) instead of a random angle within the spread
                turret.setSpreadFunction(luaHook(scriptFunction(scripts, definition, *name, "turret spread"),
                                                 "turret spread_function '" + *name + "' (" + definition.where() + ")",
                                                 &LuaAnswer::number));
            }
            if (const auto name = definition.optional<std::string>("target")) {
                // what it aims at in automatic mode; on error the nearest enemy, and the
                // function is switched off until F5
                turret.setTargetPicker(luaHook(scriptFunction(scripts, definition, *name, "turret target"),
                                               "turret target '" + *name + "' (" + definition.where() + ")",
                                               turretTargetAnswer));
            }
            return TurretDefinition{itemDefinition(definition, TurretDefinition::DefaultPrice), std::move(turret),
                                    definition.get<std::vector<std::string>>("spells", {})};
        });
    }

    std::vector<EnemyDefinition> DefinitionLoader::loadEnemies() const {
        return loadAll<EnemyDefinition>(entityFolder("enemies"), [this](const Reader& definition) {
            loadScript(scripts, definition);
            auto enemy = craftDefinition<EnemyDefinition>(definition);
            (void)definition.requiredValue("sprite");
            if (!std::filesystem::is_regular_file(engine::files::modDataPath(enemy.behaviorTree))) {
                definition.fail("behavior tree XML does not exist: " + enemy.behaviorTree);
            }
            if (!assets.findSprite(enemy.sprite)) definition.fail("unknown enemy sprite asset '" + enemy.sprite + "'");
            // "loot": a table's id, or a list of spell and turret ids
            if (const auto* loot = definition.find("loot"); loot && loot->is_string()) {
                enemy.lootTable = definition.required<std::string>("loot");
            } else if (loot) {
                enemy.loot = definition.required<std::vector<std::string>>("loot");
            }
            enemy.effects = optionalEffects(scripts, definition);
            // the death sound moved into the "death" effects (actions.json, or the enemy's own)
            if (definition.has("death_sound")) {
                engine::log::warn("{}: 'death_sound' is no longer read; put {{ \"sound\": \"...\" }} in its "
                              "\"effects\": {{ \"death\": [...] }} instead (see SHADERS.md)",
                              definition.where());
            }
            enemy.hooks = enemyHooks(scripts, definition);
            enemy.onDamage = damageHook(scripts, definition);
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
        luaPart("script", [&] { loadScript(scripts, ship); });
        luaPart("effects", [&] { result.effects = optionalEffects(scripts, ship); });
        luaPart("on_damage", [&] { result.onDamage = damageHook(scripts, ship); });
        if (const auto name = ship.optional<std::string>("controller")) {
            luaPart("controller", [&] {
                // a call that fails leaves the flying to the built-in handling
                result.handling.controller =
                    luaHook(scriptFunction(scripts, ship, *name, "ship controller"),
                            "ship controller '" + *name + "' (" + ship.where() + ")", &LuaAnswer::ran);
            });
        }
        return result;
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
                    if (!item) line.fail("'any' must be \"spell\" or \"turret\"");
                    entry.kind = LootEntry::Kind::Any;
                    entry.item = *item;
                    if (*item == inventory::ItemKind::Spell) entry.type = line.get<std::string>("type", {});
                    if (!entry.type.empty() && !engine::core::enumFromName<SpellKind>(entry.type)) {
                        line.fail("unknown spell type '" + entry.type + "' (" + engine::core::enumNameList<SpellKind>() + ")");
                    }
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
                    line.fail("each entry is exactly one of \"spell\", \"turret\", \"any\", \"scrap\", \"nothing\" or \"table\"");
                }
                table.entries.push_back(std::move(entry));
            }
            if (table.entries.empty()) definition.fail("'entries' is empty");
            return table;
        });
    }

    std::vector<ChunkGeneratorDefinition> DefinitionLoader::loadChunkGenerators() const {
        return loadAll<ChunkGeneratorDefinition>(engine::files::dataPath("assets/chunks"), [this](const Reader& definition) {
            loadScript(scripts, definition);
            auto generator = pickedByDistance<ChunkGeneratorDefinition>(definition);
            if (!generator.generate.empty()) (void)scriptFunction(scripts, definition, generator.generate, "chunk generator");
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
        runScriptFolder(scripts, "scripts/lua/pilots");
        std::vector<std::string> ids;
        const sol::optional<sol::table> order = scripts.state()["pilots"]["order"];
        if (order) {
            for (std::size_t index = 1; index <= order->size(); ++index) {
                const sol::object id = (*order)[index];
                if (id.get_type() == sol::type::string) ids.push_back(id.as<std::string>());
            }
        }
        return ids;
    }

    void DefinitionLoader::loadUnlockRules() const { runScriptFolder(scripts, "scripts/lua/unlocks"); }

    void DefinitionLoader::loadAchievements() const {
        saves::installAchievementRegistry(scripts.state());
        runScriptFolder(scripts, "scripts/lua/achievements");
    }

    void DefinitionLoader::loadScreens() const {
        ui::lua::installUiRegistry(scripts.state());
        runScriptFolder(scripts, "scripts/lua/ui");
    }

    std::vector<std::string> DefinitionLoader::loadBodies() const {
        runScriptFolder(scripts, "scripts/lua/bodies");
        std::vector<std::string> ids;
        const sol::optional<sol::table> kinds = scripts.state()["bodies"]["kinds"];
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
            loadScript(scripts, definition);
            auto structure = pickedByDistance<StructureDefinition>(definition);
            if (!structure.plan.empty()) (void)scriptFunction(scripts, definition, structure.plan, "structure plan");
            return structure;
        });
    }
}
