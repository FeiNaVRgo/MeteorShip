#include "Spell.h"
#include "Turret.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "Components/Enemy.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Events/Event.h"
#include "Utility/UtiFuncs.h"

namespace ms::inventory {

    // -------------------------------------------------------------
    // SpellFormation
    // -------------------------------------------------------------
    std::vector<float> SpellFormation::calculateAngles(std::size_t count, float baseAngleRadians) const {
        std::vector<float> angles;
        if (count == 0) return angles;
        angles.reserve(count);

        if (count == 1 || type == FormationType::None) {
            angles.push_back(baseAngleRadians);
            return angles;
        }

        constexpr float PI = std::numbers::pi_v<float>;

        switch (type) {
            case FormationType::Behind: {
                angles.push_back(baseAngleRadians);
                for (std::size_t i = 1; i < count; ++i) {
                    angles.push_back(baseAngleRadians + PI);
                }
                break;
            }
            case FormationType::BiDirectional: {
                for (std::size_t i = 0; i < count; ++i) {
                    angles.push_back(baseAngleRadians + (i % 2 == 0 ? 0.f : PI));
                }
                break;
            }
            case FormationType::TriDirectional: {
                float step = (2.f * PI) / 3.f;
                for (std::size_t i = 0; i < count; ++i) {
                    angles.push_back(baseAngleRadians + static_cast<float>(i % 3) * step);
                }
                break;
            }
            case FormationType::AboveAndBelow: {
                for (std::size_t i = 0; i < count; ++i) {
                    angles.push_back(baseAngleRadians + (i % 2 == 0 ? PI / 2.f : -PI / 2.f));
                }
                break;
            }
            case FormationType::Hexagonal: {
                float step = (2.f * PI) / 6.f;
                for (std::size_t i = 0; i < count; ++i) {
                    angles.push_back(baseAngleRadians + static_cast<float>(i % 6) * step);
                }
                break;
            }
            case FormationType::Spread:
            default: {
                float spread = (spreadAngleDegrees > 0.f)
                    ? (spreadAngleDegrees * PI / 180.f)
                    : (count > 1 ? static_cast<float>(count) * 0.15f : 0.f);
                float startAngle = baseAngleRadians - spread / 2.f;
                float step = (count > 1) ? (spread / static_cast<float>(count - 1)) : 0.f;
                for (std::size_t i = 0; i < count; ++i) {
                    angles.push_back(startAngle + static_cast<float>(i) * step);
                }
                break;
            }
        }
        return angles;
    }

    // -------------------------------------------------------------
    // Payload Implementation
    // -------------------------------------------------------------
    Spell* Payload::drawNextSpell(bool& wrapped) {
        if (!turret) return nullptr;

        while (turret->deckCursor < turret->deckOrder.size()) {
            std::size_t slotIdx = turret->deckOrder[turret->deckCursor++];
            // a spell that has used up its uses stays in the slot but is skipped (L6)
            if (slotIdx < turret->spellOrder.size() && turret->spellOrder[slotIdx].has_value() &&
                !turret->spellOrder[slotIdx]->getStats().usedUp()) {
                return &(*turret->spellOrder[slotIdx]);
            }
        }

        // Deck is exhausted; check if wand wrapping is allowed in this cast
        if (!wrapped && !turret->deckOrder.empty()) {
            wrapped = true;
            turret->deckCursor = 0;
            while (turret->deckCursor < turret->deckOrder.size()) {
                std::size_t slotIdx = turret->deckOrder[turret->deckCursor++];
                if (slotIdx < turret->spellOrder.size() && turret->spellOrder[slotIdx].has_value() &&
                    !turret->spellOrder[slotIdx]->getStats().usedUp()) {
                    return &(*turret->spellOrder[slotIdx]);
                }
            }
        }

        return nullptr;
    }

    std::vector<std::unique_ptr<Payload::PayloadNode>> Payload::evaluateDraw(
        int drawCount,
        CastState& state,
        bool& wrapped,
        std::size_t recursionDepth) {

        std::vector<std::unique_ptr<PayloadNode>> nodes;
        if (recursionDepth > 16) return nodes;

        while (drawCount > 0) {
            Spell* spell = drawNextSpell(wrapped);
            if (!spell) break;

            const auto& stats = spell->getStats();
            float cost = stats.manaDrain.value_or(0.f);

            // Mana check: If not enough mana, spell cannot be cast
            if (turret->mana < cost) {
                --drawCount;
                continue;
            }

            turret->mana -= cost;
            // a cast spends one use; the copy in the turret's slot keeps the count (L6)
            if (auto& uses = spell->getStats().uses; uses && *uses > 0) --*uses;
            state.manaDrain += cost;
            state.castDelay += stats.castDelay.value_or(0.f);
            state.rechargeTime += stats.rechargeTime.value_or(0.f);

            auto& projType = spell->getProjectileType();

            // 1. Modifiers: Modify the current cast state and draw +1 spell
            if (auto* mod = std::get_if<ProjectileModifier>(&projType)) {
                state.modifiers.combine(mod->getStats());
                if (mod->hook.onInit || mod->hook.onUpdate || mod->hook.onCollision || mod->hook.onDeath) {
                    state.modifierHooks.push_back(mod->hook);
                }
                // In Noita, modifier takes 1 draw action and grants +1 draw action -> net change 0
                continue;
            }

            // 2. Multicast: Consumes 1 draw action and adds multicast->draw
            if (auto* multi = std::get_if<Multicast>(&projType)) {
                --drawCount;
                drawCount += multi->draw;
                if (multi->formation.has_value()) {
                    state.formation = multi->formation;
                }
                state.modifiers.combine(multi->getStats());
                continue;
            }

            // 3. Utility
            if (auto* uti = std::get_if<Utility>(&projType)) {
                if (uti->uti) {
                    state.utilityFuncs.push_back(uti->uti);
                }
                --drawCount;
                auto node = std::make_unique<PayloadNode>(*spell);
                node->combinedStats.combine(state.modifiers);
                node->modifierHooks = state.modifierHooks;
                node->utility = state.utilityFuncs;
                nodes.push_back(std::move(node));
                continue;
            }

            // 4. Projectile / StaticProjectile / Material / Other
            --drawCount;
            auto node = std::make_unique<PayloadNode>(*spell);
            node->combinedStats.combine(state.modifiers);
            node->modifierHooks = state.modifierHooks;

            if (auto* proj = std::get_if<Projectile>(&projType)) {
                if (proj->hook.hasAnyHook()) {
                    node->modifierHooks.push_back(proj->hook);
                }
            } else if (auto* staticProj = std::get_if<StaticProjectile>(&projType)) {
                if (staticProj->hook.hasAnyHook()) {
                    node->modifierHooks.push_back(staticProj->hook);
                }
            }

            node->utility = state.utilityFuncs;

            // Check if this projectile is a trigger spell:
            if (node->combinedStats.triggerType != TriggerType::None) {
                // In Noita, a trigger spell's payload starts a sub-draw from the deck
                CastState subState;
                node->children = evaluateDraw(1, subState, wrapped, recursionDepth + 1);
                node->payloadFormation = subState.formation.value_or(SpellFormation{});

                state.manaDrain += subState.manaDrain;
                state.castDelay += subState.castDelay;
                state.rechargeTime += subState.rechargeTime;
            }

            nodes.push_back(std::move(node));
        }

        return nodes;
    }

    namespace {
        ShootableSpell convertNodeToShootable(const Payload::PayloadNode& node) {
            ShootableSpell shootable;
            shootable.spell = node.spell;
            shootable.finalStats = node.combinedStats;
            shootable.payloadFormation = node.payloadFormation;
            shootable.modifierHooks = SharedList<ProjectileModifierHook>(node.modifierHooks);
            shootable.utility = node.utility;
            std::vector<ShootableSpell> payload;
            for (const auto& child : node.children) {
                if (child) {
                    payload.push_back(convertNodeToShootable(*child));
                }
            }
            shootable.payload = SharedList<ShootableSpell>(std::move(payload));
            return shootable;
        }
    }

    void Payload::flattenTree(const std::vector<std::unique_ptr<PayloadNode>>& nodes, const CastState& state) {
        if (nodes.empty()) return;

        PayloadedSpells group;
        group.formation = state.formation.value_or(SpellFormation{});
        group.castDelay = std::max(0.f, turret->stats.castDelay + state.castDelay);
        group.rechargeTime = std::max(0.f, turret->stats.rechargeTime + state.rechargeTime);
        group.totalManaDrain = state.manaDrain;

        for (const auto& node : nodes) {
            if (!node) continue;
            group.spellsToShot.push_back(node->spell);
            group.resolvedSpells.push_back(convertNodeToShootable(*node));
        }

        toShoot.push_back(std::move(group));
    }

    std::vector<Payload::PayloadedSpells>& Payload::gatherPayloadedSpells() {
        toShoot.clear();
        rootNodes.clear();

        if (!turret || turret->deckOrder.empty()) {
            return toShoot;
        }

        // If deck was at the end when firing, trigger recharge immediately
        if (turret->deckCursor >= turret->deckOrder.size()) {
            turret->rechargeRemaining = std::max(0.f, turret->stats.rechargeTime + turret->cycleRechargeModifier);
            turret->resetDeck();
            return toShoot;
        }

        bool wrapped = false;
        CastState state;
        int initialDraw = std::max<int>(1, static_cast<int>(turret->stats.spellsPerCast));

        rootNodes = evaluateDraw(initialDraw, state, wrapped, 0);
        flattenTree(rootNodes, state);

        // Apply wand cooldowns according to Noita rules:
        if (wrapped || turret->deckCursor >= turret->deckOrder.size()) {
            turret->cycleRechargeModifier += state.rechargeTime;
            turret->rechargeRemaining = std::max(0.f, turret->stats.rechargeTime + turret->cycleRechargeModifier);
            turret->resetDeck();
        } else {
            turret->castDelayRemaining = std::max(0.f, turret->stats.castDelay + state.castDelay);
        }

        return toShoot;
    }
}
