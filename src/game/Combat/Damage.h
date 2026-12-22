#ifndef METEORSHIP_DAMAGE_H
#define METEORSHIP_DAMAGE_H

#include <functional>
#include <unordered_map>

#include "engine/ECS/Entity.h"
#include "engine/ECS/ComponentMark.h"

namespace ms::engine {
    class World;
}
namespace ms::ship {
    struct GivenTrait; // Ship/Traits.h
}
namespace ms::combat {
    // The one damage type list (Lua: DamageType; JSON: "fire", "frost"...).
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
        Bite,
        Gravity // a black hole swallowing it
    };

    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_damage_amount_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.fields = LuaFields::AsWritten, .lua = &lua_damage_amount_helpers) DamageAmount {
        DamageType type = DamageType::Projectile;
        float amount = 1.f;
        float critChance = 0.f; // 0..1, from the spell's crit_chance_bonus (L6)
        float radius = 0.f;     // px; above 0 a hit also damages everything this close (L6)
    };

    // a critical hit does this many times the damage
    inline constexpr float CritMultiplier = 2.f;

    // What an "on_damage" hook gets (Lua: DamageContext).
    struct DamageContext {
        engine::World& world;
        engine::ecs::Entity entity{};                 // what is about to take the damage
        float amount = 0.f;                   // after resistances; the hook may change it
        DamageType damageType = DamageType::Projectile;
        bool critical = false;
        MS_LUA_MAYBE engine::ecs::Entity source = engine::ecs::NullEntity; // who is credited (a shot's shooter)
        float health = 0.f;                   // its health before this hit
        const ship::GivenTrait* trait = nullptr; // whose hook it is, when a pilot's or an item's (Ship/Traits.h)
    };

    // "on_damage" of an enemy or the ship ("behavior"), or set from Lua with
    // ecs:set_on_damage: runs before any damage lands on the entity, from any source,
    // and may change context.amount (Lua: return a number). Armour, shields, a second
    // life (return less than context.health). The ship's pilot and items have theirs after it.
    struct OnDamage {
        std::function<void(DamageContext&)> hook;
    };

    // "resistances" of an enemy or the ship: damage of a type is multiplied by its
    // factor (0 = immune, 0.5 = half, 2 = double). Types not listed do full damage.
    struct Resistances {
        std::unordered_map<DamageType, float> factors;
        // "slow": how much of what slows it does (Slowed.h); under 1 it can't be frozen
        float slow = 1.f;

        [[nodiscard]] float factorFor(const DamageType type) const {
            const auto found = factors.find(type);
            return found == factors.end() ? 1.f : found->second;
        }
    };
}

#endif //METEORSHIP_DAMAGE_H
