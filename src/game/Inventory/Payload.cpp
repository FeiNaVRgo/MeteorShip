#include "game/Inventory/Payload.h"

#include <algorithm>

#include "game/Inventory/Turret.h"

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

            // Add Trigger and its kin take a draw and fire the next projectile in the deck
            if (const auto* other = std::get_if<Other>(&kind); other && other->addsTrigger) {
                --drawCount;
                if (auto node = addTrigger(*other, state, wrapped, recursionDepth)) nodes.push_back(std::move(node));
                continue;
            }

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

            // a utility spell is cast like a shot, but runs its function instead of
            // making a projectile (combat::castSpell); it has no trigger payload
            if (std::holds_alternative<Utility>(kind)) {
                nodes.push_back(std::move(node));
                continue;
            }

            // projectile, static projectile, material or other
            if (const auto* hook = ownHook(kind); hook && hook->hasAnyHook()) node->modifierHooks.push_back(*hook);

            // a trigger spell's payload is a sub-draw from the deck
            if (node->combinedStats.triggerType != TriggerType::None) {
                drawTriggerPayload(*node, state, wrapped, recursionDepth);
            }

            nodes.push_back(std::move(node));
        }
        return nodes;
    }

    void Payload::drawTriggerPayload(PayloadNode& node, CastState& state, bool& wrapped,
                                     const std::size_t recursionDepth) {
        CastState subState;
        node.children = evaluateDraw(1, subState, wrapped, recursionDepth + 1);
        node.payloadFormation = subState.formation.value_or(SpellFormation{});
        state.manaDrain += subState.manaDrain;
        state.castDelay += subState.castDelay;
        state.rechargeTime += subState.rechargeTime;
    }

    // Add Trigger, as https://noita.wiki.gg/wiki/Add_Trigger describes it. Looking ahead
    // in what is left of the deck (it doesn't wrap around):
    // - the target is the first projectile, static projectile, material or utility spell.
    //   Modifiers on the way are copied into the cast for free (their stats, hooks, cast
    //   delay and recharge apply, their mana and uses don't); multicasts, "other" spells
    //   and other Add Triggers are skipped and do nothing.
    // - no target, or a target with no projectile of its own (a utility spell): it fails.
    //   Nothing is fired and the skipped spells stay in the deck to be cast as usual (the
    //   modifier copies still apply).
    // - otherwise the skipped spells and the target are discarded and the target spends a
    //   use. If a projectile, static projectile, material or utility spell (uses not
    //   checked) is still in the deck after it, the target's projectile is fired with the
    //   adder's trigger, carrying the next spell drawn; its own cast delay, recharge,
    //   spread, crit and trigger are ignored, and its mana is free. With no such spell the
    //   target is cast as it is, for free, and releases nothing.
    std::unique_ptr<Payload::PayloadNode> Payload::addTrigger(const Other& adder, CastState& state, bool& wrapped,
                                                              const std::size_t recursionDepth) {
        const auto& order = turret->deckOrder;
        // the spell at a deck position, or nullptr for an empty slot
        const auto spellAt = [this, &order](const std::size_t index) -> Spell* {
            const std::size_t slot = order[index];
            if (slot >= turret->spellOrder.size() || !turret->spellOrder[slot]) return nullptr;
            return &*turret->spellOrder[slot];
        };
        const auto castable = [](const Spell& spell) { return spell.isProjectile() || spell.isUtility(); };

        std::size_t index = turret->deckCursor;
        Spell* target = nullptr;
        for (; index < order.size(); ++index) {
            Spell* spell = spellAt(index);
            // a used-up spell is out of the deck, as when drawing
            if (!spell || spell->getStats().usedUp()) continue;
            if (castable(*spell)) {
                target = spell;
                break;
            }
            if (const auto* modifier = std::get_if<ProjectileModifier>(&spell->getProjectileType())) {
                const auto& stats = modifier->getStats();
                state.modifiers.combine(stats);
                if (modifier->hook.hasAnyHook()) state.modifierHooks.push_back(modifier->hook);
                state.castDelay += stats.castDelay.value_or(0.f);
                state.rechargeTime += stats.rechargeTime.value_or(0.f);
            }
        }
        if (!target || target->isUtility()) return nullptr;

        bool hasPayload = false;
        for (std::size_t after = index + 1; after < order.size() && !hasPayload; ++after) {
            const Spell* spell = spellAt(after);
            hasPayload = spell && castable(*spell);
        }

        turret->deckCursor = index + 1;
        if (auto& uses = target->getStats().uses; uses && *uses > 0) --*uses;

        auto node = std::make_unique<PayloadNode>(*target);
        auto& stats = node->combinedStats;
        if (hasPayload) {
            stats.castDelay.reset();
            stats.rechargeTime.reset();
            stats.spreadModification.reset();
            stats.critChanceBonus.reset();
        } else {
            state.castDelay += stats.castDelay.value_or(0.f);
            state.rechargeTime += stats.rechargeTime.value_or(0.f);
        }
        stats.combine(state.modifiers);
        node->modifierHooks = state.modifierHooks;
        if (const auto* hook = ownHook(target->getProjectileType()); hook && hook->hasAnyHook()) {
            node->modifierHooks.push_back(*hook);
        }
        if (!hasPayload) return node;

        stats.triggerType = *adder.addsTrigger;
        if (const auto& timer = adder.getStats().timerLifeTime) stats.timerLifeTime = timer;
        drawTriggerPayload(*node, state, wrapped, recursionDepth);
        return node;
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

    std::optional<ShootableSpell> shotOf(const Spell& spell) {
        const auto& kind = spell.getProjectileType();
        const auto* other = std::get_if<Other>(&kind);
        if ((!spell.isProjectile() && !spell.isUtility()) || (other && other->addsTrigger)) return std::nullopt;
        std::vector<ProjectileModifierHook> hooks;
        if (const auto* hook = ownHook(kind); hook && hook->hasAnyHook()) hooks.push_back(*hook);
        return ShootableSpell{.spell = spell, .finalStats = spell.getStats(), .payloadFormation = {},
                              .modifierHooks = SharedList<ProjectileModifierHook>(std::move(hooks)), .payload = {}};
    }
}
