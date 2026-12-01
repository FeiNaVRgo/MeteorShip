#include "Turret.h"
#include "Payload.h"

#include "Utility/Random.h"
#include "ECS/World.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Systems/Drawing/Actions.h"
#include "Systems/Drawing/Effects.h"
#include "Systems/Projectiles/ProjectileSpawner.h"

namespace ms::inventory {
    Turret::Turret(std::string name, std::optional<sf::Sprite> icon,
                   const std::size_t spellSlotCount, const TurretStats& stats)
        : name(std::move(name)),
          icon(std::move(icon)),
          spellOrder(std::min(spellSlotCount, stats.capacity)),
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

    bool Turret::updateCooldown(const float elapsedTime) {
        castDelayRemaining = std::max(0.f, castDelayRemaining - elapsedTime);
        bool recharged = false;
        if (rechargeRemaining > 0.f) {
            rechargeRemaining = std::max(0.f, rechargeRemaining - elapsedTime);
            if (rechargeRemaining == 0.f) {
                resetDeck();
                recharged = true;
            }
        }
        mana = std::min(stats.manaMax, mana + stats.manaChargeSpeed * elapsedTime);
        return recharged;
    }

    void Turret::resetDeck() {
        deckOrder.clear();
        deckOrder.reserve(spellOrder.size());
        for (std::size_t index = 0; index < spellOrder.size(); ++index) {
            if (spellOrder[index]) deckOrder.push_back(index);
        }
        if (stats.shuffle) std::ranges::shuffle(deckOrder, utility::random().engine());
        deckCursor = 0;
        cycleRechargeModifier = 0.f;
    }

    void Turret::shoot(World& world, const ecs::Entity owner,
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
                        angle += sf::degrees(utility::random().uniform(-spread, spread)).asRadians();
                    }
                    ++shotsFired;
                }
                // a utility spell runs its function and makes no projectile
                if (ms::systems::castSpell(world, owner, origin, angle, stats.speedMultiplier, spells[i]) !=
                    ecs::NullEntity) {
                    fired = true;
                }
            }
        }
        if (fired && !fireSound.empty()) ms::systems::playSound(world, fireSound, fireVolume);
        // at the muzzle; the turret's own "fire" effects first (a muzzle flash), then the ship's
        if (fired) ms::systems::triggerAction(world, "fire", owner, origin, {.effects = effects});
    }

    bool Turret::setSpell(const std::size_t slot, Spell spell) {
        if (slot >= spellOrder.size()) return false;
        spellOrder[slot] = std::move(spell);
        resetDeck();
        return true;
    }

    std::size_t Turret::addSpellSlot() {
        if (spellOrder.size() >= stats.capacity) return spellOrder.size();
        spellOrder.emplace_back(std::nullopt);
        resetDeck();
        return spellOrder.size() - 1;
    }

    bool Turret::removeSpellSlot(const std::size_t index) {
        if (index >= spellOrder.size() || spellOrder[index]) return false;
        spellOrder.erase(spellOrder.begin() + static_cast<std::ptrdiff_t>(index));
        resetDeck();
        return true;
    }

    bool Turret::resizeSpellSlots(const std::size_t count) {
        if (count > stats.capacity) return false;
        if (count < spellOrder.size() &&
            std::any_of(spellOrder.begin() + static_cast<std::ptrdiff_t>(count), spellOrder.end(),
                        [](const auto& spell) { return spell.has_value(); })) {
            return false;
        }
        spellOrder.resize(count);
        resetDeck();
        return true;
    }
}
