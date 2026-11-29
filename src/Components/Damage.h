#ifndef METEORSHIP_DAMAGE_H
#define METEORSHIP_DAMAGE_H

namespace ms::components {
    // The one damage type list (L5; Lua: ComponentDamageType). Nothing reads it yet:
    // it is reserved for resistances, so every hit currently does full damage.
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
    };
}

#endif //METEORSHIP_DAMAGE_H
