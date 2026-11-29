#include "Payload.h"

#include <algorithm>

#include "Inventory/Turret.h"

namespace ms::inventory {
    namespace {
        ShootableSpell toShootable(const Payload::PayloadNode& node) {
            std::vector<ShootableSpell> payload;
            for (const auto& child : node.children) {
                if (child) payload.push_back(toShootable(*child));
            }
            return {
                .spell = node.spell,
                .finalStats = node.combinedStats,
                .payloadFormation = node.payloadFormation,
                .modifierHooks = SharedList<ProjectileModifierHook>(node.modifierHooks),
                .utility = node.utility,
                .payload = SharedList<ShootableSpell>(std::move(payload)),
            };
        }
    }

    Spell* Payload::drawNextSpell(bool& wrapped) {
        if (!turret) return nullptr;
        // a spell that has used up its uses stays in the slot but is skipped (L6)
        const auto drawFromCursor = [this]() -> Spell* {
            while (turret->deckCursor < turret->deckOrder.size()) {
                const std::size_t slot = turret->deckOrder[turret->deckCursor++];
                if (slot < turret->spellOrder.size() && turret->spellOrder[slot] &&
                    !turret->spellOrder[slot]->getStats().usedUp()) {
                    return &*turret->spellOrder[slot];
                }
            }
            return nullptr;
        };

        if (auto* spell = drawFromCursor()) return spell;
        // the deck is exhausted: a cast may wrap around to the start once
        if (wrapped || turret->deckOrder.empty()) return nullptr;
        wrapped = true;
        turret->deckCursor = 0;
        return drawFromCursor();
    }

    std::vector<std::unique_ptr<Payload::PayloadNode>> Payload::evaluateDraw(
        int drawCount, CastState& state, bool& wrapped, const std::size_t recursionDepth) {
        std::vector<std::unique_ptr<PayloadNode>> nodes;
        if (recursionDepth > MaxTriggerDepth) return nodes;

        while (drawCount > 0) {
            Spell* spell = drawNextSpell(wrapped);
            if (!spell) break;

            const auto& stats = spell->getStats();
            const float cost = stats.manaDrain.value_or(0.f);
            // not enough mana: the draw is spent, the spell isn't cast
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

            auto& kind = spell->getProjectileType();

            // a modifier shapes the spells after it; it takes a draw and gives one back
            if (const auto* modifier = std::get_if<ProjectileModifier>(&kind)) {
                state.modifiers.combine(modifier->getStats());
                if (modifier->hook.hasAnyHook()) state.modifierHooks.push_back(modifier->hook);
                continue;
            }

            // a multicast takes one draw and adds its own
            if (const auto* multicast = std::get_if<Multicast>(&kind)) {
                drawCount += multicast->draw - 1;
                if (multicast->formation) state.formation = multicast->formation;
                state.modifiers.combine(multicast->getStats());
                continue;
            }

            --drawCount;
            auto node = std::make_unique<PayloadNode>(*spell);
            node->combinedStats.combine(state.modifiers);
            node->modifierHooks = state.modifierHooks;

            if (const auto* utility = std::get_if<Utility>(&kind)) {
                if (utility->uti) state.utilityFuncs.push_back(utility->uti);
                node->utility = state.utilityFuncs;
                nodes.push_back(std::move(node));
                continue;
            }

            // projectile, static projectile, material or other
            if (const auto* hook = ownHook(kind); hook && hook->hasAnyHook()) node->modifierHooks.push_back(*hook);
            node->utility = state.utilityFuncs;

            // a trigger spell's payload is a sub-draw from the deck
            if (node->combinedStats.triggerType != TriggerType::None) {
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

    void Payload::flattenTree(const std::vector<std::unique_ptr<PayloadNode>>& nodes, const CastState& state) {
        if (nodes.empty()) return;

        PayloadedSpells group{
            .formation = state.formation.value_or(SpellFormation{}),
            .resolvedSpells = {},
            .castDelay = std::max(0.f, turret->stats.castDelay + state.castDelay),
            .rechargeTime = std::max(0.f, turret->stats.rechargeTime + state.rechargeTime),
            .totalManaDrain = state.manaDrain,
        };
        for (const auto& node : nodes) {
            if (node) group.resolvedSpells.push_back(toShootable(*node));
        }
        toShoot.push_back(std::move(group));
    }

    std::vector<Payload::PayloadedSpells>& Payload::gatherPayloadedSpells() {
        toShoot.clear();
        if (!turret || turret->deckOrder.empty()) return toShoot;

        const auto startRecharge = [this] {
            turret->rechargeRemaining = std::max(0.f, turret->stats.rechargeTime + turret->cycleRechargeModifier);
            turret->resetDeck();
        };

        // the deck was used up by the last cast: recharge now
        if (turret->deckCursor >= turret->deckOrder.size()) {
            startRecharge();
            return toShoot;
        }

        bool wrapped = false;
        CastState state;
        const int initialDraw = std::max(1, static_cast<int>(turret->stats.spellsPerCast));
        flattenTree(evaluateDraw(initialDraw, state, wrapped), state);

        // wand cooldowns, Noita rules: the end of the deck recharges, otherwise cast delay
        if (wrapped || turret->deckCursor >= turret->deckOrder.size()) {
            turret->cycleRechargeModifier += state.rechargeTime;
            startRecharge();
        } else {
            turret->castDelayRemaining = std::max(0.f, turret->stats.castDelay + state.castDelay);
        }
        return toShoot;
    }
}
