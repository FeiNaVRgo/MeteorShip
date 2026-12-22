#include "game/Items/Spell/SpellType.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <sol/sol.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Texture.hpp>

#include "engine/Core/Reflection.h"
#include "engine/ECS/World.h"
#include "engine/Files/Json.h"
#include "engine/Scripting/LuaHook.h"
#include "game/Content/DefinitionJson.h"
#include "game/Content/LoadContext.h"
#include "game/Lua/Hooks.h"

namespace ms::items {
    using namespace inventory;
    using content::LoadContext;
    using engine::files::json::readFields;
    using engine::scripting::LuaAnswer;
    using engine::scripting::luaHook;

    // ---- its file ----

    namespace {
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
        std::optional<engine::graphics::Light> projectileLight(const Reader& file, const Spell& spell) {
            if (auto light = file.optional<engine::graphics::Light>("light")) {
                if (light->radius <= 0.f) return std::nullopt;
                return light;
            }
            const sf::Sprite* sprite = spell.getProjectileSprite() ? &spell.getProjectileSprite()->sprite
                                                                  : spell.getIcon();
            if (!sprite) return std::nullopt;
            return engine::graphics::Light{.color = brightColor(*sprite), .intensity = 0.8f, .radius = 80.f};
        }

        ProjectileModifierHook spellHooks(const LoadContext& context, const Reader& file) {
            ProjectileModifierHook hooks;
            if (!file.has("behavior")) return hooks;
            const auto behavior = file.child("behavior");
            for (const auto& [key, slot] : ProjectileModifierHook::slots) {
                const auto name = behavior.optional<std::string>(key);
                if (!name) continue;
                // a hook that fails is switched off until F5, for every projectile of this spell
                hooks.*slot = lua::spellHook(slot, context.function(file, *name, "spell behavior"),
                                             "spell hook " + std::string(key) + " (" + file.where() + ")");
            }
            return hooks;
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
        SpellFormation luaFormation(const LoadContext& context, const Reader& file, const std::string& name) {
            return SpellFormation{luaHook(
                context.function(file, name, "formation"), "formation '" + name + "' (" + file.where() + ")",
                [](const LuaAnswer& answer, const std::size_t count, float) { return formationAnswer(answer, count); })};
        }

        ProjectileStats spellStats(const Reader& file, const bool makesProjectile) {
            // a projectile always has a speed, so a speed modifier adds to it (B9)
            auto stats = readFields(file, ProjectileStats{
                .speed = makesProjectile ? std::optional(DefaultProjectileSpeed) : std::nullopt,
                .lifeTime = makesProjectile ? 5.f : 0.f});
            // "crit_change_bonus" is the old spelling, still read so older files keep working
            if (!stats.critChanceBonus) stats.critChanceBonus = file.optional<float>("crit_change_bonus");
            return stats;
        }

        ProjectileType spellKind(const LoadContext& context, const Reader& file, const SpellKind kind, ProjectileStats stats) {
            switch (kind) {
                case SpellKind::Projectile:
                    return Projectile{std::move(stats), spellHooks(context, file)};
                case SpellKind::StaticProjectile:
                    return StaticProjectile{std::move(stats), spellHooks(context, file)};
                case SpellKind::Modifier:
                    return ProjectileModifier{spellHooks(context, file), std::move(stats)};
                case SpellKind::Material:
                    return Material{std::move(stats)};
                case SpellKind::Other: {
                    // "adds_trigger": Add Trigger and its kin (Payload::addTrigger)
                    const auto addsTrigger = file.optional<TriggerType>("adds_trigger");
                    if (addsTrigger == TriggerType::None) file.fail("'adds_trigger' can't be none");
                    if (addsTrigger == TriggerType::Timer && !stats.timerLifeTime) {
                        file.fail("'adds_trigger': \"timer\" needs a 'timer_life_time' stat");
                    }
                    return Other{std::move(stats), addsTrigger};
                }
                case SpellKind::Multicast: {
                    const int draw = file.nonNegative("draw", 2);
                    std::optional<SpellFormation> formation;
                    if (const auto name = file.optional<std::string>("formation")) {
                        // a built-in layout ("spread", "hexagonal"...), or else a Lua function
                        // from the spell's script (B5)
                        if (const auto type = engine::core::enumFromName<FormationType>(*name)) {
                            formation.emplace(*type, file.get("spread_angle_degrees", 0.f));
                        } else {
                            formation.emplace(luaFormation(context, file, *name));
                        }
                    }
                    return Multicast{draw, formation, std::move(stats)};
                }
                case SpellKind::Utility: {
                    // runs on every cast with a CastContext (world, owner, origin, aim_angle);
                    // switched off after its first error until F5, like spell hooks
                    const auto name = file.required<std::string>("function");
                    return Utility{luaHook(context.function(file, name, "utility spell"),
                                           "utility spell '" + name + "' (" + file.where() + ")"),
                                   std::move(stats)};
                }
            }
            file.fail("unknown spell kind");
        }
    }

    SpellDefinition ItemType<Spell>::read(const Reader& file, content::ItemDefinition common, const LoadContext& context) {
        const auto kind = file.get("type", SpellKind::Projectile);
        // an "other" that adds a trigger fires the next spell's projectile, not its own
        const bool makesProjectile = kind == SpellKind::Projectile || kind == SpellKind::StaticProjectile ||
                                     kind == SpellKind::Material ||
                                     (kind == SpellKind::Other && !file.has("adds_trigger"));
        auto stats = spellStats(file.child("stats"), makesProjectile);

        Spell spell{file.required<std::string>("name"), spellKind(context, file, kind, std::move(stats)), context.icon(file)};
        if (file.has("projectile_sprite")) spell.setProjectileSprite(context.sprite(file, "projectile_sprite"));
        spell.setDescription(file.get<std::string>("description", {}));
        spell.setProjectileGlow(std::max(0.f, file.get("glow", 3.5f)));
        if (const auto size = file.optional<sf::Vector2f>("hitbox")) {
            if (!(size->x > 0.f) || !(size->y > 0.f)) file.fail("'hitbox' must be [width, height] above 0");
            spell.setProjectileSize(*size);
        }
        if (makesProjectile) spell.setProjectileLight(projectileLight(file, spell));
        spell.setEffects(context.effects(file));
        return {std::move(common), engine::core::enumName(kind), std::move(spell)};
    }

    // ---- its card ----

    namespace {
        // "bi_directional" -> "Bi directional"
        template<typename E>
        std::string displayName(const E value) {
            std::string name = engine::core::enumName(value);
            for (auto& c : name) {
                if (c == '_') c = ' ';
            }
            if (!name.empty() && name.front() >= 'a' && name.front() <= 'z') name.front() = static_cast<char>(name.front() - 'a' + 'A');
            return name;
        }

        std::string triggerName(const TriggerType trigger) {
            switch (trigger) {
                case TriggerType::Collision: return "On hit";
                case TriggerType::Timer: return "On timer";
                case TriggerType::Expiration: return "On expiry";
                case TriggerType::None: break;
            }
            return "None";
        }

        // what a trigger spell's projectile waits for before it releases its payload
        std::string triggerWhen(const TriggerType trigger) {
            switch (trigger) {
                case TriggerType::Collision: return "when it hits something";
                case TriggerType::Timer: return "when its timer runs out";
                case TriggerType::Expiration: return "when it ends";
                case TriggerType::None: break;
            }
            return "";
        }

        struct KindText {
            std::string kind;
            std::string description;
            bool relative = false; // its numbers change other spells
        };

        KindText textOf(const ProjectileType& type) {
            return std::visit([]<typename K>(const K& kind) -> KindText {
                if constexpr (std::is_same_v<K, Projectile>) {
                    return {"Projectile", "Fires a projectile."};
                } else if constexpr (std::is_same_v<K, StaticProjectile>) {
                    return {"Static projectile", "Places a projectile that stays where it is cast."};
                } else if constexpr (std::is_same_v<K, Material>) {
                    return {"Material", "Fires a shot of material."};
                } else if constexpr (std::is_same_v<K, Utility>) {
                    return {"Utility", "Does its work when cast instead of firing a projectile."};
                } else if constexpr (std::is_same_v<K, ProjectileModifier>) {
                    return {"Modifier", "Changes the spells cast after it.", true};
                } else if constexpr (std::is_same_v<K, Multicast>) {
                    return {"Multicast",
                            kind.draw == 1 ? std::string("Casts the next spell along with it.")
                                           : std::format("Casts the next {} spells at once.", kind.draw),
                            true};
                } else {
                    static_assert(std::is_same_v<K, Other>, "a new spell kind needs its card text");
                    if (kind.addsTrigger) {
                        return {"Trigger",
                                "The next projectile releases the spell after it " + triggerWhen(*kind.addsTrigger) + ".",
                                true};
                    }
                    return {"Other", "Fires a projectile."};
                }
            }, type);
        }

        std::string formationText(const SpellFormation& formation) {
            if (formation.hasFunction()) return "Custom";
            auto text = displayName(formation.type);
            if (formation.type == FormationType::Spread && formation.spreadAngleDegrees > 0.f) {
                text += " " + formatNumber(formation.spreadAngleDegrees) + Degrees;
            }
            return text;
        }
    }

    std::string_view ItemType<Spell>::lookOf(const Spell& spell) {
        if (spell.is<ProjectileModifier>()) return "modifier";
        if (spell.is<Multicast>()) return "multicast";
        if (spell.is<Utility>()) return "utility";
        const auto* other = std::get_if<Other>(&spell.getProjectileType());
        // projectiles, static ones, material and the rest all fire something of their own
        return other && other->addsTrigger ? "trigger" : "projectile";
    }

    ItemInfo ItemType<Spell>::describe(const Spell& spell) {
        const auto& stats = spell.getStats();
        auto [kind, description, relative] = textOf(spell.getProjectileType());
        ItemInfo info{.name = spell.getName(), .kind = std::move(kind), .look = std::string(lookOf(spell)),
                      .description = spell.getDescription().empty() ? std::move(description) : spell.getDescription(),
                      .icon = spell.getIcon()};
        auto& lines = info.stats;
        const auto add = [&lines](std::string label, std::string value) {
            lines.push_back({std::move(label), std::move(value)});
        };
        // a modifier's numbers are changes; a projectile's are its own
        const auto amount = [relative](const float value) { return relative ? formatSigned(value) : formatNumber(value); };

        if (stats.uses) add("Uses", *stats.uses <= 0 ? "0 (used up)" : std::to_string(*stats.uses));
        if (stats.manaDrain) add("Mana drain", formatNumber(*stats.manaDrain));
        if (stats.damage) add("Damage", amount(*stats.damage));
        if (stats.damageType) add("Damage type", displayName(*stats.damageType));
        if (stats.critChanceBonus) add("Critical chance", formatSigned(*stats.critChanceBonus) + "%");
        if (stats.radius) add("Explosion radius", amount(*stats.radius) + " px");
        if (stats.speed) add("Speed", amount(*stats.speed));
        if (stats.spreadModification) add("Spread", formatSigned(*stats.spreadModification) + Degrees);
        if (stats.castDelay) add("Cast delay", formatSigned(*stats.castDelay) + " s");
        if (stats.rechargeTime) add("Recharge time", formatSigned(*stats.rechargeTime) + " s");
        if (stats.lifeTime > 0.f) add("Lifetime", amount(stats.lifeTime) + " s");
        if (stats.timerLifeTime) add("Timer", formatNumber(*stats.timerLifeTime) + " s");
        if (stats.triggerType != TriggerType::None) add("Trigger", triggerName(stats.triggerType));
        if (stats.Piercing) add("Piercing", "Yes");
        if (stats.damageEvery) add("Damage every", formatNumber(*stats.damageEvery) + " s");
        if (stats.Penetrating) add("Penetrating", "Yes");
        if (stats.friendlyFire) add("Friendly fire", "Yes");

        if (const auto* multicast = std::get_if<Multicast>(&spell.getProjectileType())) {
            add("Draws", std::to_string(multicast->draw));
            if (multicast->formation) add("Formation", formationText(*multicast->formation));
        }
        if (const auto* other = std::get_if<Other>(&spell.getProjectileType()); other && other->addsTrigger) {
            add("Adds trigger", triggerName(*other->addsTrigger));
        }
        return info;
    }

    // ---- a saved run ----

    SpellSave ItemType<Spell>::save(const Spell& spell) { return {.id = spell.getId(), .uses = spell.getStats().uses}; }

    void ItemType<Spell>::restore(Spell& spell, const SpellSave& saved, const content::Catalog&) {
        // casts it had left; a spell with unlimited uses stays unlimited
        if (saved.uses && spell.getStats().uses) spell.getStats().uses = std::max(0, *saved.uses);
    }
}
