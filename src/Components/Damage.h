#ifndef METEORSHIP_DAMAGE_H
#define METEORSHIP_DAMAGE_H

#include <unordered_map>

namespace ms::components {
    // The one damage type list (Lua: ComponentDamageType; JSON: "fire", "frost"...).
    // A spell's "damage_type" says what its shots deal (default projectile); contact
    // damage is melee. Resistances scale damage by type.
    enum class DamageType {
        Projectile,
        Fire,
        Frost,
        Electric,
        Poison,
        Explosion,
        Melee,
        Drill,
        Slice,
        Healing,
        Radioactive,
        Curse,
        Holy,
        Bite
    };

    struct DamageAmount {
        DamageType type = DamageType::Projectile;
        float amount = 1.f;
        float critChance = 0.f; // 0..1, from the spell's crit_chance_bonus (L6)
        float radius = 0.f;     // px; above 0 a hit also damages everything this close (L6)
    };

    // a critical hit does this many times the damage
    inline constexpr float CritMultiplier = 2.f;

    // "resistances" of an enemy or the ship: damage of a type is multiplied by its
    // factor (0 = immune, 0.5 = half, 2 = double). Types not listed do full damage.
    struct Resistances {
        std::unordered_map<DamageType, float> factors;

        [[nodiscard]] float factorFor(const DamageType type) const {
            const auto found = factors.find(type);
            return found == factors.end() ? 1.f : found->second;
        }
    };
}

#endif //METEORSHIP_DAMAGE_H
