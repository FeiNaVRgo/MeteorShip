#include "game/Inventory/ItemInfo.h"

#include <cmath>
#include <format>
#include <type_traits>
#include <utility>
#include <variant>

#include "game/Inventory/Item.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "engine/Core/Reflection.h"

namespace ms::inventory {
    namespace {
        constexpr auto Degrees = "°";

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

        std::string yesNo(const bool value) { return value ? "Yes" : "No"; }

        struct KindText {
            std::string kind;
            std::string description;
            bool relative = false; // its numbers change other spells
        };

        KindText kindOf(const ProjectileType& type) {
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

    const std::string* ItemInfo::stat(const std::string& label) const {
        for (const auto& line : stats) {
            if (line.label == label) return &line.value;
        }
        return nullptr;
    }

    std::string formatNumber(const float value) {
        // two decimals at most, without trailing zeros
        const float rounded = std::round(value * 100.f) / 100.f;
        std::string text = std::format("{:.2f}", rounded == 0.f ? 0.f : rounded);
        while (text.back() == '0') text.pop_back();
        if (text.back() == '.') text.pop_back();
        return text;
    }

    std::string formatSigned(const float value) {
        const auto text = formatNumber(value);
        return text != "0" && text.front() != '-' ? "+" + text : text;
    }

    ItemInfo describe(const Spell& spell) {
        const auto& stats = spell.getStats();
        auto [kind, description, relative] = kindOf(spell.getProjectileType());
        ItemInfo info{.name = spell.getName(), .kind = std::move(kind),
                      .description = spell.getDescription().empty() ? std::move(description) : spell.getDescription()};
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

    ItemInfo describe(const Turret& turret) {
        const auto& stats = turret.getStats();
        ItemInfo info{.name = turret.getName(), .kind = "Turret",
                      .description = turret.getDescription()};
        auto& lines = info.stats;
        const auto add = [&lines](std::string label, std::string value) {
            lines.push_back({std::move(label), std::move(value)});
        };
        add("Shuffle", yesNo(stats.shuffle));
        add("Spells/cast", std::to_string(stats.spellsPerCast));
        add("Cast delay", formatNumber(stats.castDelay) + " s");
        add("Recharge time", formatNumber(stats.rechargeTime) + " s");
        add("Mana max", formatNumber(stats.manaMax));
        add("Mana charge", formatNumber(stats.manaChargeSpeed) + "/s");
        add("Capacity", std::to_string(stats.capacity));
        add("Spread", formatNumber(stats.spread) + Degrees);
        add("Speed", "x" + formatNumber(stats.speedMultiplier));
        add("Aim", turret.getTargetMode() == TurretTargetMode::Automatic ? "Automatic" : "Manual (mouse)");
        add("Mana", std::format("{:.0f} / {:.0f}", std::floor(turret.getMana()), stats.manaMax));
        if (turret.getRechargeRemaining() > 0.f) add("Recharging", formatNumber(turret.getRechargeRemaining()) + " s");
        return info;
    }

    ItemInfo describe(const Item& item) {
        return item.visit([](const auto& held) { return describe(held); });
    }
}
