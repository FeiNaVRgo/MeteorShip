#ifndef METEORSHIP_PROJECTILE_H
#define METEORSHIP_PROJECTILE_H

#include <unordered_set>
#include <vector>
#include "Components/Team.h"
#include "ECS/Entity.h"
#include "Inventory/Spell.h"

namespace ms::components {
    struct Projectile {
        ecs::Entity owner = ecs::NullEntity;
        // side of whoever fired it; same-team targets are not hit unless friendlyFire
        Team team = Team::Neutral;
        float lifeTime = 1.f; //seconds
        float age = 0.f;
        float speedMultiplier = 1.f;
        bool friendlyFire = false;
        bool piercing = false;
        bool penetrating = false;
        bool pendingRemoval = false;
        inventory::TriggerType triggerType = inventory::TriggerType::None;
        inventory::SpellFormation payloadFormation;
        float timer = 0.f;
        // shared with every other projectile from the same cast; never edited in place
        inventory::SharedList<inventory::ShootableSpell> payload;
        inventory::SharedList<inventory::ProjectileModifierHook> modifierHooks;
        std::unordered_set<ecs::Entity> hitEntities;
        std::unordered_set<ecs::Entity> damagedEntities;
    };
}

#endif //METEORSHIP_PROJECTILE_H
