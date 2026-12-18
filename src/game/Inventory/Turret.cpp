#include "game/Inventory/Turret.h"
#include "game/Inventory/Payload.h"

#include "engine/Core/Random.h"
#include "engine/ECS/World.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "game/Inventory/InventoryEvents.h"
#include "game/Drawing/Actions.h"
#include "game/Drawing/Effects.h"
#include "game/Combat/ProjectileSpawner.h"

namespace ms::inventory {
    Turret::Turret(std::string name, std::optional<sf::Sprite> icon, const TurretStats& stats)
        : name(std::move(name)),
          icon(std::move(icon)),
          spellOrder(stats.capacity),
          stats(stats),
          mana(this->stats.manaMax) {
        resetDeck();
    }

    TurretTargetMode Turret::toggleTargetMode() {
        targetMode = targetMode == TurretTargetMode::Automatic
            ? TurretTargetMode::Manual
            : TurretTargetMode::Automatic;
        return targetMode;
    }

    bool Turret::updateCooldown(const float cooldownTime, const float manaTime) {
        castDelayRemaining = std::max(0.f, castDelayRemaining - cooldownTime);
        bool recharged = false;
        if (rechargeRemaining > 0.f) {
            rechargeRemaining = std::max(0.f, rechargeRemaining - cooldownTime);
            if (rechargeRemaining == 0.f) {
                resetDeck();
                recharged = true;
            }
        }
        mana = std::min(stats.manaMax, mana + stats.manaChargeSpeed * manaTime);
        return recharged;
    }

    void Turret::resetDeck() {
        deckOrder.clear();
        deckOrder.reserve(spellOrder.size());
        for (std::size_t index = 0; index < spellOrder.size(); ++index) {
            if (spellOrder[index]) deckOrder.push_back(index);
        }
        if (stats.shuffle) std::ranges::shuffle(deckOrder, engine::core::random().engine());
        deckCursor = 0;
        cycleRechargeModifier = 0.f;
    }

    void Turret::shoot(engine::World& world, const engine::ecs::Entity owner,
                       const sf::Vector2f origin, const float aimAngleRadians) {
        if (!readyToShoot()) return;
        if (onFire && !onFire(world, owner, origin, aimAngleRadians)) return;

        Payload payload(this);
        auto& vec_payloads = payload.gatherPayloadedSpells();
        bool fired = false;

        for (const auto& payloadGroup : vec_payloads) {
            const auto& spells = payloadGroup.resolvedSpells;
            if (spells.empty()) continue;

            auto angles = payloadGroup.formation.calculateAngles(spells.size(), aimAngleRadians);
            for (std::size_t i = 0; i < spells.size(); ++i) {
                float angle = (i < angles.size()) ? angles[i] : aimAngleRadians;
                // spread (degrees): each shot leaves up to this far either side of its aim (L6),
                // or where the turret's spread_function says (B7); a utility spell isn't a
                // shot, so it gets its aim as is
                const float spread = std::max(
                    0.f, stats.spread + spells[i].finalStats.spreadModification.value_or(0.f));
                if (!spells[i].spell.isUtility()) {
                    std::optional<float> spreadAngle;
                    if (spreadFunction) {
                        const auto function = spreadFunction; // a copy: it may change the turret
                        SpreadContext context{.world = world, .owner = owner, .aimAngle = angle,
                                              .spreadDegrees = spread, .index = i + 1, .count = spells.size(),
                                              .shotNumber = shotsFired};
                        spreadAngle = function(context);
                    }
                    if (spreadAngle) {
                        angle = *spreadAngle;
                    } else if (spread > 0.f) {
                        angle += sf::degrees(engine::core::random().uniform(-spread, spread)).asRadians();
                    }
                    ++shotsFired;
                }
                // a utility spell runs its function and makes no projectile
                if (ms::combat::castSpell(world, owner, origin, angle, stats.speedMultiplier, spells[i]) !=
                    engine::ecs::NullEntity) {
                    fired = true;
                }
            }
        }
        if (fired && !fireSound.empty()) ms::drawing::playSound(world, fireSound, fireVolume);
        // at the muzzle; the turret's own "fire" effects first (a muzzle flash), then the ship's
        if (fired) world.raise(TurretFired{.entity = owner, .position = origin, .effects = effects.get()});
    }

    bool Turret::setSpell(const std::size_t slot, Spell spell) {
        if (slot >= spellOrder.size()) return false;
        spellOrder[slot] = std::move(spell);
        resetDeck();
        return true;
    }

    bool Turret::clearSpell(const std::size_t slot) {
        if (slot >= spellOrder.size()) return false;
        spellOrder[slot].reset();
        resetDeck();
        return true;
    }

    void Turret::setMana(const float value) { mana = std::clamp(value, 0.f, stats.manaMax); }
}
