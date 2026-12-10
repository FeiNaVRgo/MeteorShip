#include "game/Content/DefinitionLoader.h"

#include <algorithm>
#include <charconv>
#include <cmath>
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
#include "game/Content/ShapeJson.h"
#include "engine/ECS/World.h"
#include "game/Scripting/AchievementRegistry.h"
#include "game/Scripting/ScreenRegistry.h"
#include "game/Scripting/HookAnswer.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/AssetManager.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Log.h"

namespace ms::content {
    namespace {
        using engine::utility::json::Reader;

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
        std::optional<engine::components::Light> projectileLight(const Reader& definition, const inventory::Spell& spell) {
            if (auto light = optionalLight(definition)) {
                if (light->radius <= 0.f) return std::nullopt;
                return light;
            }
            const sf::Sprite* sprite = spell.getProjectileSprite() ? &spell.getProjectileSprite()->sprite
                                                                  : spell.getIcon();
            if (!sprite) return std::nullopt;
            return engine::components::Light{.color = brightColor(*sprite), .intensity = 0.8f, .radius = 80.f};
        }

        // "effects": its "lua" entries look in the definition's "script" unless they name another
        std::shared_ptr<const ActionTable> optionalEffects(engine::scripting::ScriptManager& scripts, const Reader& definition) {
            if (!definition.has("effects")) return nullptr;
            return parseActionTable(definition.child("effects"),
                                    {.manager = &scripts, .defaultScript = definition.get<std::string>("script", {})});
        }

        // "type" in a spell file
        enum class SpellKind { Projectile, StaticProjectile, Modifier, Material, Other, Multicast, Utility };

        // the largest score, scrap or price a file may give, so sums can't overflow
        constexpr int MaxAmount = 1'000'000;

        // assets/entities/<category>, where the entity definitions are
        std::filesystem::path entityFolder(const std::string_view category) {
            return engine::utility::dataPath("assets/entities") / category;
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
                const auto object = engine::utility::json::readObjectFile(path, "entity definition");
                const Reader reader(object, path.string());
                Definition definition = read(reader);
                if (!ids.insert(definition.id).second) reader.fail("duplicate id '" + definition.id + "'");
                definitions.push_back(std::move(definition));
            } catch (const std::exception& error) {
                engine::logging::error("Skipping {}: {}", path.string(), error.what());
            }
            return definitions;
        }

        // "price": a whole number of scrap, or -1 for "not sold in the shop"
        int shopPrice(const Reader& definition, const int fallback) {
            const int price = definition.get("price", fallback);
            if (price < -1) definition.fail("'price' must be -1 (not sold) or more");
            return std::min(price, MaxAmount);
        }

        // "spawn": the loot tiers a spell or turret turns up at, and how often (SpawnTiers)
        SpawnTiers spawnTiers(const Reader& definition) {
            SpawnTiers spawn;
            const auto* value = definition.find("spawn");
            if (!value) return spawn;
            if (value->is_bool()) {
                spawn.never = !value->as_bool();
                return spawn;
            }
            const auto reader = definition.child("spawn");
            spawn.tiers = reader.required<std::vector<int>>("tiers");
            for (const int tier : spawn.tiers) {
                if (tier < 0 || tier > MaxLootTier) {
                    reader.fail("'spawn' tiers go from 0 to " + std::to_string(MaxLootTier));
                }
            }
            // no tiers at all: it never turns up by itself
            spawn.never = spawn.tiers.empty();
            if (reader.has("weights")) {
                spawn.weights = reader.required<std::vector<float>>("weights");
                if (spawn.weights.size() != spawn.tiers.size()) reader.fail("'spawn' needs one weight per tier");
                for (const float weight : spawn.weights) {
                    if (weight < 0.f) reader.fail("'spawn' weights must not be negative");
                }
            }
            return spawn;
        }

        const engine::graphics::AnimatedSprite& spriteAsset(const engine::utility::AssetManager& assets, const Reader& definition,
                                                   const std::string_view key) {
            const auto name = definition.required<std::string>(key);
            if (const auto* sprite = assets.findSprite(name)) return *sprite;
            definition.fail("unknown sprite asset '" + name + "' in '" + std::string(key) + "'");
        }

        std::optional<sf::Sprite> optionalIcon(const engine::utility::AssetManager& assets, const Reader& definition) {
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
                                                  engine::utility::AssetManager& assets, const std::string& id,
                                                  const inventory::TurretStats& stats) {
            const std::string what = "draw_turret for turret '" + id + "'";
            try {
                const auto draw = scripts.function(std::string(TurretLookScript), "draw_turret");
                auto* function = draw.get();
                if (function == nullptr) {
                    engine::logging::writeOnce<engine::logging::Level::Error>(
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
                const sol::protected_function_result result = (*function)(id, table);
                if (!engine::scripting::checkLuaResult(result, what)) return std::nullopt;
                const auto answer = result.get<sol::object>();
                if (!answer.is<sf::Image>()) {
                    engine::logging::error("Lua {} must return an sf.Image", what);
                    return std::nullopt;
                }
                return assets.addSprite("Turret-" + id, answer.as<sf::Image&>()).sprite;
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Error>(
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
                auto function = scriptFunction(scripts, definition, *name, "spell behavior");
                // a hook that fails is switched off until F5; the ref's cache is shared, so
                // every projectile copied from this spell sees that
                hooks.*slot = [function = std::move(function), slotName = key,
                               what = "spell hook " + std::string(key) + " (" + definition.where() + ")"](
                                  inventory::ModifierContext& context) {
                    // some hooks answer (on_collision: keep / destroy, on_damage: an amount...)
                    if (const auto result = function.call(what, context)) {
                        scripting::applyHookAnswer(slotName, *result, context, what);
                    }
                };
            }
            return hooks;
        }

        // an enemy's "behavior": on_spawn / on_death / on_contact from its "script"; null without any
        std::shared_ptr<const components::EnemyHooks> enemyHooks(engine::scripting::ScriptManager& scripts,
                                                                  const Reader& definition) {
            if (!definition.has("behavior")) return nullptr;
            const auto behavior = definition.child("behavior");
            auto hooks = std::make_shared<components::EnemyHooks>();
            for (const auto& [key, slot] : components::EnemyHooks::slots) {
                const auto name = behavior.optional<std::string>(key);
                if (!name) continue;
                // a hook that fails is switched off until F5, for every enemy of this kind
                (*hooks).*slot = [function = scriptFunction(scripts, definition, *name, "enemy behavior"),
                                  what = "enemy hook " + std::string(key) + " (" + definition.where() + ")"](
                                     components::EnemyContext& context) { (void)function.call(what, context); };
            }
            return hooks;
        }

        // "behavior": { "on_damage": name } of an enemy or the ship, as an OnDamage hook:
        // the function may return the damage to take instead. Empty without one.
        std::function<void(components::DamageContext&)> damageHook(engine::scripting::ScriptManager& scripts,
                                                                  const Reader& definition) {
            if (!definition.has("behavior")) return {};
            const auto name = definition.child("behavior").optional<std::string>("on_damage");
            if (!name) return {};
            return [function = scriptFunction(scripts, definition, *name, "on_damage"),
                    what = "on_damage '" + *name + "' (" + definition.where() + ")"](
                       components::DamageContext& context) {
                if (const auto result = function.call(what, context)) {
                    if (const auto amount = scripting::numberAnswer(*result, what)) {
                        context.amount = std::max(0.f, *amount);
                    }
                }
            };
        }

        // What a turret's "target" function returned: an entity (aim at it), an
        // sf.Vector2f (aim there) or nil (no target: hold fire). Anything else is logged
        // once and counts as no answer, so the nearest enemy is used.
        std::optional<inventory::TurretTarget> turretTargetAnswer(const sol::protected_function_result& result,
                                                                  const std::string& what) {
            const auto type = result.return_count() == 0 ? sol::type::lua_nil : result.get_type();
            if (type == sol::type::lua_nil || type == sol::type::none) return inventory::TurretTarget{};
            if (type == sol::type::number) return inventory::TurretTarget{.entity = result.get<engine::ecs::Entity>()};
            if (type == sol::type::userdata && result.get<sol::object>().is<sf::Vector2f>()) {
                return inventory::TurretTarget{.point = result.get<sf::Vector2f>()};
            }
            engine::logging::writeOnce<engine::logging::Level::Warn>(what + " answer",
                                                     "{} must return an entity, an sf.Vector2f or nil", what);
            return std::nullopt;
        }

        // "resistances": {"fire": 0.5, "explosion": 0} -> damage multipliers by type
        std::optional<components::Resistances> optionalResistances(const Reader& definition) {
            const auto* value = definition.find("resistances");
            if (!value) return std::nullopt;
            if (!value->is_object()) definition.fail("'resistances' must be an object like {\"fire\": 0.5}");
            components::Resistances resistances;
            for (const auto& entry : value->as_object()) {
                const std::string name(entry.key());
                const auto type = engine::utility::json::as<components::DamageType>(boost::json::value(name),
                                                                            "resistances." + name, definition.where());
                const auto factor = engine::utility::json::as<float>(entry.value(), "resistances." + name, definition.where());
                if (factor < 0.f) definition.fail("'resistances." + name + "' must not be negative");
                resistances.factors[type] = factor;
            }
            return resistances;
        }

        // A multicast's "formation" naming a Lua function: (count, base_angle) -> a list of
        // `count` angles in radians. A wrong answer is logged once and the shots go
        // straight; an error switches it off until F5.
        inventory::SpellFormation luaFormation(engine::scripting::ScriptManager& scripts, const Reader& definition,
                                               const std::string& name) {
            return inventory::SpellFormation{
                [function = scriptFunction(scripts, definition, name, "formation"),
                 what = "formation '" + name + "' (" + definition.where() + ")"](
                    const std::size_t count, const float baseAngle) -> std::optional<std::vector<float>> {
                    const auto result = function.call(what, count, baseAngle);
                    if (!result) return std::nullopt;
                    if (result->get_type() == sol::type::table) {
                        std::vector<float> angles;
                        const sol::table list = *result;
                        for (std::size_t index = 1; index <= list.size(); ++index) {
                            const sol::optional<double> angle = list[index];
                            if (!angle || !std::isfinite(*angle)) break;
                            angles.push_back(static_cast<float>(*angle));
                        }
                        if (angles.size() == count) return angles;
                    }
                    engine::logging::writeOnce<engine::logging::Level::Warn>(what + " answer",
                                                             "{} must return a list of {} angles (radians)", what,
                                                             count);
                    return std::nullopt;
                }};
        }

        inventory::ProjectileStats spellStats(const Reader& stats, const bool makesProjectile) {
            // "crit_change_bonus" is the old spelling, still read so older files keep working
            auto critChance = stats.optional<float>("crit_chance_bonus");
            if (!critChance) critChance = stats.optional<float>("crit_change_bonus");
            return {
                .uses = stats.optional<int>("uses").transform([&](const int uses) {
                    if (uses < 0) stats.fail("'uses' must not be negative");
                    return uses;
                }),
                .manaDrain = stats.optional<float>("mana_drain"),
                .castDelay = stats.optional<float>("cast_delay"),
                .rechargeTime = stats.optional<float>("recharge_time"),
                .spreadModification = stats.optional<float>("spread_modification"),
                .radius = stats.optional<float>("radius"),
                // a projectile always has a speed, so a speed modifier adds to it (B9)
                .speed = makesProjectile ? std::optional(stats.get("speed", inventory::DefaultProjectileSpeed))
                                         : stats.optional<float>("speed"),
                .critChanceBonus = critChance,
                .damage = stats.optional<float>("damage"),
                .damageType = stats.optional<components::DamageType>("damage_type"),
                .damageEvery = stats.optional<float>("damage_every"),
                .lifeTime = stats.get("life_time", makesProjectile ? 5.f : 0.f),
                .timerLifeTime = stats.optional<float>("timer_life_time"),
                .friendlyFire = stats.get("friendly_fire", false),
                .Piercing = stats.get("piercing", false),
                .Penetrating = stats.get("penetrating", false),
                .triggerType = stats.get("trigger", inventory::TriggerType::None),
            };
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
                        if (const auto type = engine::utility::enumFromName<inventory::FormationType>(*name)) {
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
                    return inventory::Utility{
                        [function = scriptFunction(scripts, definition, name, "utility spell"),
                         what = "utility spell '" + name + "' (" + definition.where() + ")"](
                            inventory::CastContext& context) { (void)function.call(what, context); },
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
            return SpellDefinition{
                .id = definition.required<std::string>("id"),
                .type = engine::utility::enumName(kind),
                .spell = std::move(spell),
                .enemyOnly = definition.get("enemy_only", false),
                .starting = definition.get("starting", false),
                .price = shopPrice(definition, SpellDefinition::DefaultPrice),
                .spawn = spawnTiers(definition),
                .locked = definition.get<std::string>("locked", {}),
            };
        });
    }

    std::vector<TurretDefinition> DefinitionLoader::loadTurrets() const {
        return loadAll<TurretDefinition>(entityFolder("turrets"), [this](const Reader& definition) {
            loadScript(scripts, definition);
            if (definition.has("spell_slots")) definition.fail("'spell_slots' was removed; set 'stats.capacity' instead");
            const auto statsReader = definition.child("stats");
            const inventory::TurretStats defaults;
            const inventory::TurretStats stats{
                .shuffle = statsReader.get("shuffle", defaults.shuffle),
                .spellsPerCast = statsReader.get("spells_per_cast", defaults.spellsPerCast),
                .castDelay = statsReader.get("cast_delay", defaults.castDelay),
                .rechargeTime = statsReader.get("recharge_time", defaults.rechargeTime),
                .manaMax = statsReader.get("mana_max", defaults.manaMax),
                .manaChargeSpeed = statsReader.get("mana_charge_speed", defaults.manaChargeSpeed),
                .capacity = statsReader.get("capacity", defaults.capacity),
                .spread = statsReader.get("spread", defaults.spread),
                .speedMultiplier = statsReader.get("speed_multiplier", defaults.speedMultiplier),
            };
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
                turret.setOnFireHook([function = scriptFunction(scripts, definition, *name, "turret on_fire"),
                                      what = "turret on_fire '" + *name + "'"](
                                         engine::World& world, const engine::ecs::Entity owner, const sf::Vector2f origin,
                                         const float aimAngle) {
                    const auto result = function.call(what, &world, owner, origin, aimAngle);
                    return result && result->get_type() == sol::type::boolean && result->get<bool>();
                });
            }
            if (const auto name = definition.optional<std::string>("spread_function")) {
                // where each shot goes (radians) instead of a random angle within the spread
                turret.setSpreadFunction([function = scriptFunction(scripts, definition, *name, "turret spread"),
                                          what = "turret spread_function '" + *name + "' (" + definition.where() + ")"](
                                             inventory::SpreadContext& context) -> std::optional<float> {
                    const auto result = function.call(what, context);
                    if (!result) return std::nullopt;
                    return scripting::numberAnswer(*result, what);
                });
            }
            if (const auto name = definition.optional<std::string>("target")) {
                // what it aims at in automatic mode; on error the nearest enemy, and the
                // function is switched off until F5
                turret.setTargetPicker([function = scriptFunction(scripts, definition, *name, "turret target"),
                                        what = "turret target '" + *name + "' (" + definition.where() + ")"](
                                           inventory::TargetContext& context) -> std::optional<inventory::TurretTarget> {
                    const auto result = function.call(what, context);
                    if (!result) return std::nullopt;
                    return turretTargetAnswer(*result, what);
                });
            }
            return TurretDefinition{
                .id = id,
                .turret = std::move(turret),
                .spells = definition.get<std::vector<std::string>>("spells", {}),
                .enemyOnly = definition.get("enemy_only", false),
                .starting = definition.get("starting", false),
                .price = shopPrice(definition, TurretDefinition::DefaultPrice),
                .spawn = spawnTiers(definition),
                .locked = definition.get<std::string>("locked", {}),
            };
        });
    }

    std::vector<EnemyDefinition> DefinitionLoader::loadEnemies() const {
        return loadAll<EnemyDefinition>(entityFolder("enemies"), [this](const Reader& definition) {
            loadScript(scripts, definition);
            const EnemyDefinition defaults;
            EnemyDefinition enemy{
                .id = definition.required<std::string>("id"),
                .name = definition.required<std::string>("name"),
                .sprite = definition.required<std::string>("sprite"),
                .behaviorTree = definition.required<std::string>("behavior_tree"),
                .parameters = definition.get<engine::utility::json::Object>("parameters", {}),
                .health = definition.positive("health", defaults.health),
                .drag = definition.nonNegative("drag", defaults.drag),
                .maxAcceleration = definition.nonNegative("max_acceleration", defaults.maxAcceleration),
                .contactDamage = definition.get("contact_damage", defaults.contactDamage),
                .score = std::min(definition.nonNegative("score", defaults.score), MaxAmount),
                .turrets = definition.get<std::vector<std::string>>("turrets", {}),
                .fireRange = definition.nonNegative("fire_range", defaults.fireRange),
                .autoFire = definition.get("auto_fire", defaults.autoFire),
                .farDistance = definition.positive("far_distance", defaults.farDistance),
                .dropChance = definition.optional<float>("drop_chance").transform([](const float chance) {
                    return std::clamp(chance, 0.f, 1.f);
                }),
                .scrap = std::min(definition.nonNegative("scrap", defaults.scrap), MaxAmount),
                .collisionShape = shape_json::readCollisionShape(definition.object(), definition.where()),
                .hitboxes = shape_json::readHitboxes(definition.object(), definition.where()),
            };
            if (!std::filesystem::is_regular_file(engine::utility::modDataPath(enemy.behaviorTree))) {
                definition.fail("behavior tree XML does not exist: " + enemy.behaviorTree);
            }
            if (!assets.findSprite(enemy.sprite)) definition.fail("unknown enemy sprite asset '" + enemy.sprite + "'");
            // "loot": a table's id, or a list of spell and turret ids
            if (const auto* loot = definition.find("loot"); loot && loot->is_string()) {
                enemy.lootTable = definition.required<std::string>("loot");
            } else if (loot) {
                enemy.loot = definition.required<std::vector<std::string>>("loot");
            }
            enemy.light = optionalLight(definition);
            if (enemy.light && enemy.light->radius <= 0.f) enemy.light.reset();
            enemy.effects = optionalEffects(scripts, definition);
            // the death sound moved into the "death" effects (actions.json, or the enemy's own)
            if (definition.has("death_sound")) {
                engine::logging::warn("{}: 'death_sound' is no longer read; put {{ \"sound\": \"...\" }} in its "
                              "\"effects\": {{ \"death\": [...] }} instead (see SHADERS.md)",
                              definition.where());
            }
            enemy.glow = std::clamp(definition.get("glow", 0.f), 0.f, 4.f);
            enemy.scale = definition.positive("scale", enemy.scale);
            if (definition.has("color")) enemy.color = parseColor(definition, "color", sf::Color::White);
            enemy.hooks = enemyHooks(scripts, definition);
            enemy.onDamage = damageHook(scripts, definition);
            if (const auto* bar = definition.find("health_bar")) {
                components::HealthBar look;
                if (bar->is_bool()) {
                    if (bar->as_bool()) definition.fail("'health_bar' must be false or an object");
                    look.visible = false;
                } else {
                    const auto reader = definition.child("health_bar");
                    look.width = reader.positive("width", look.width);
                    look.height = reader.positive("height", look.height);
                    look.above = reader.get("above", look.above);
                    look.lowBelow = std::clamp(reader.get("low_below", look.lowBelow), 0.f, 1.f);
                    look.always = reader.get("always", look.always);
                    look.color = parseColor(reader, "color", look.color);
                    look.lowColor = parseColor(reader, "low_color", look.lowColor);
                }
                enemy.healthBar = look;
            }
            if (const auto whenFar = definition.optional<std::string>("when_far")) {
                if (*whenFar != "return" && *whenFar != "remove") {
                    definition.fail("'when_far' must be \"return\" or \"remove\"");
                }
                enemy.removeWhenFar = *whenFar == "remove";
            }
            enemy.resistances = optionalResistances(definition);
            return enemy;
        });
    }

    ShipDefinition DefinitionLoader::loadShip(const std::filesystem::path& path, const std::size_t mountCount) const {
        const auto object = engine::utility::json::readObjectFile(path, "ship layout");
        const Reader ship(object, path.string());
        const ShipDefinition defaults;
        const components::Player handling = defaults.handling;

        ShipDefinition result{
            .sprite = ship.get("sprite", defaults.sprite),
            .handling = {
                .thrust = ship.nonNegative("thrust", handling.thrust),
                .reverseThrust = ship.nonNegative("reverse_thrust", handling.reverseThrust),
                .turnRate = ship.nonNegative("turn_rate", handling.turnRate),
                .maxSpeed = ship.positive("max_speed", handling.maxSpeed),
            },
            .drag = ship.nonNegative("drag", defaults.drag),
            .health = ship.positive("health", defaults.health),
            .invulnerabilityTime = ship.nonNegative("invulnerability_time", defaults.invulnerabilityTime),
            .turretMounts = {},
            .collisionShape = shape_json::readCollisionShape(object, path.string()),
            .hitboxes = shape_json::readHitboxes(object, path.string()),
        };
        for (const auto& mount : ship.required<std::vector<engine::utility::json::Object>>("turret_mounts")) {
            const Reader point(mount, path.string());
            result.turretMounts.emplace_back(point.required<float>("x"), point.required<float>("y"));
        }
        if (result.turretMounts.size() < mountCount) ship.fail("the ship needs at least one hardpoint per turret mount");
        result.light = optionalLight(ship);
        if (result.light && result.light->radius <= 0.f) result.light.reset();
        result.glow = std::clamp(ship.get("glow", 0.f), 0.f, 4.f);
        if (ship.has("color")) result.color = parseColor(ship, "color", sf::Color::White);
        result.resistances = optionalResistances(ship);
        if (ship.has("pickups")) {
            const auto pickups = ship.child("pickups");
            auto& tuning = result.pickups;
            tuning.pickupRadius = pickups.nonNegative("radius", tuning.pickupRadius);
            tuning.magnetRadius = pickups.nonNegative("magnet_radius", tuning.magnetRadius);
            tuning.magnetSpeed = pickups.nonNegative("magnet_speed", tuning.magnetSpeed);
            tuning.blinkTime = pickups.nonNegative("blink_time", tuning.blinkTime);
            tuning.interactRadius = pickups.nonNegative("interact_radius", tuning.interactRadius);
            tuning.throwSpeed = pickups.nonNegative("throw_speed", tuning.throwSpeed);
        }

        // The Lua parts. A broken script, controller or "lua" effect is logged and left
        // out instead of failing the file: there is no run without a ship, and the
        // built-in handling and default effects keep it playable while you fix it (F5).
        const auto luaPart = [&ship](const std::string_view what, const auto& load) {
            try {
                load();
            } catch (const std::exception& error) {
                engine::logging::error("{}; the ship goes without its {}", error.what(), what);
            }
        };
        luaPart("script", [&] { loadScript(scripts, ship); });
        luaPart("effects", [&] { result.effects = optionalEffects(scripts, ship); });
        luaPart("on_damage", [&] { result.onDamage = damageHook(scripts, ship); });
        if (const auto name = ship.optional<std::string>("controller")) {
            luaPart("controller", [&] {
                result.handling.controller =
                    [function = scriptFunction(scripts, ship, *name, "ship controller"),
                     what = "ship controller '" + *name + "' (" + ship.where() + ")"](
                        components::ShipContext& context) { return function.call(what, context).has_value(); };
            });
        }
        return result;
    }

    std::vector<LootTableDefinition> DefinitionLoader::loadLootTables() const {
        return loadAll<LootTableDefinition>(engine::utility::dataPath("assets/loot"), [](const Reader& definition) {
            LootTableDefinition table{
                .id = definition.required<std::string>("id"),
                .chance = std::clamp(definition.get("chance", 1.f), 0.f, 1.f),
                .rolls = std::clamp(definition.get("rolls", 1), 0, 32),
                .tierOffset = std::clamp(definition.get("tier_offset", 0), -MaxLootTier, MaxLootTier),
            };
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

            for (const auto& object : definition.required<std::vector<engine::utility::json::Object>>("entries")) {
                const Reader line(object, definition.where());
                LootEntry entry{.weight = line.nonNegative("weight", 1.f)};
                int kinds = 0;
                if (line.has("spell")) {
                    ++kinds;
                    entry.kind = LootEntry::Kind::Spell;
                    entry.id = line.required<std::string>("spell");
                }
                if (line.has("turret")) {
                    ++kinds;
                    entry.kind = LootEntry::Kind::Turret;
                    entry.id = line.required<std::string>("turret");
                }
                if (line.has("any")) {
                    ++kinds;
                    const auto what = line.required<std::string>("any");
                    if (what == "spell") {
                        entry.kind = LootEntry::Kind::AnySpell;
                        entry.id = line.get<std::string>("type", {});
                        if (!entry.id.empty() && !engine::utility::enumFromName<SpellKind>(entry.id)) {
                            line.fail("unknown spell type '" + entry.id + "' (" + engine::utility::enumNameList<SpellKind>() + ")");
                        }
                    } else if (what == "turret") {
                        entry.kind = LootEntry::Kind::AnyTurret;
                    } else {
                        line.fail("'any' must be \"spell\" or \"turret\"");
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
        return loadAll<ChunkGeneratorDefinition>(engine::utility::dataPath("assets/chunks"), [this](const Reader& definition) {
            loadScript(scripts, definition);
            ChunkGeneratorDefinition generator{
                .id = definition.required<std::string>("id"),
                .weight = definition.nonNegative("weight", 1.f),
                .minDistance = definition.nonNegative("min_distance", 0),
                .maxDistance = definition.get("max_distance", -1),
                .script = definition.get<std::string>("script", {}),
            };
            if (generator.maxDistance < -1) definition.fail("'max_distance' must be -1 (no limit) or more");
            if (generator.maxDistance >= 0 && generator.maxDistance < generator.minDistance) {
                definition.fail("'max_distance' is less than 'min_distance'");
            }
            if (const auto name = definition.optional<std::string>("generate")) {
                (void)scriptFunction(scripts, definition, *name, "chunk generator");
                generator.generate = *name;
            }
            return generator;
        });
    }

    namespace {
        // runs every .lua file in the folder (relative to the data folder), in name order,
        // each once; a script that fails is logged and skipped
        void runScriptFolder(engine::scripting::ScriptManager& scripts, const std::string_view folder) {
            const auto directory = engine::utility::dataPath(folder);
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
                    engine::logging::error("Skipping {}: {}", path, error.what());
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
        scripting::installAchievementRegistry(scripts.state());
        runScriptFolder(scripts, "scripts/lua/achievements");
    }

    void DefinitionLoader::loadScreens() const {
        scripting::installScreenRegistry(scripts.state());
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
        return loadAll<StructureDefinition>(engine::utility::dataPath("assets/structures"), [this](const Reader& definition) {
            loadScript(scripts, definition);
            StructureDefinition structure{
                .id = definition.required<std::string>("id"),
                .weight = definition.nonNegative("weight", 1.f),
                .minDistance = definition.nonNegative("min_distance", 0),
                .maxDistance = definition.get("max_distance", -1),
                .script = definition.get<std::string>("script", {}),
            };
            if (structure.maxDistance < -1) definition.fail("'max_distance' must be -1 (no limit) or more");
            if (structure.maxDistance >= 0 && structure.maxDistance < structure.minDistance) {
                definition.fail("'max_distance' is less than 'min_distance'");
            }
            if (const auto name = definition.optional<std::string>("plan")) {
                (void)scriptFunction(scripts, definition, *name, "structure plan");
                structure.plan = *name;
            }
            return structure;
        });
    }
}
