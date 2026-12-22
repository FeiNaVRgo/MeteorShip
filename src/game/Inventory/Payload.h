#ifndef METEORSHIP_PAYLOAD_H
#define METEORSHIP_PAYLOAD_H

// One cast of a turret, Noita style: draws spells from the turret's deck, lets
// modifiers and multicasts shape the ones after them, nests trigger payloads, spends
// mana and works out the cast delay and recharge.

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "game/Inventory/Spell.h"

namespace ms::inventory {
    class Turret;

    // The shot that spell makes when it is cast by itself, without a turret, its costs or other
    // spells; nullopt for one that makes none (a modifier, a multicast, an Add Trigger).
    [[nodiscard]] std::optional<ShootableSpell> shotOf(const Spell& spell);

    class Payload {
    public:
        // the shots of one cast that leave in one formation
        struct PayloadedSpells {
            SpellFormation formation;
            std::vector<ShootableSpell> resolvedSpells;
            float castDelay = 0.f;
            float rechargeTime = 0.f;
            float totalManaDrain = 0.f;
        };

        struct PayloadNode {
            Spell spell;
            ProjectileStats combinedStats;
            SpellFormation payloadFormation;
            std::vector<ProjectileModifierHook> modifierHooks;
            std::vector<std::unique_ptr<PayloadNode>> children;

            explicit PayloadNode(Spell s) : spell(std::move(s)), combinedStats(spell.getStats()) {}
        };

    private:
        // a trigger's payload may hold another trigger; this deep and no further
        static constexpr std::size_t MaxTriggerDepth = 16;

        struct CastState {
            ProjectileStats modifiers;
            std::vector<ProjectileModifierHook> modifierHooks;
            std::optional<SpellFormation> formation;
            float castDelay = 0.f;
            float rechargeTime = 0.f;
            float manaDrain = 0.f;
        };

        Turret* turret = nullptr;
        std::vector<PayloadedSpells> toShoot;

        // the next usable spell in the deck; may wrap around to the start once per cast
        Spell* drawNextSpell(bool& wrapped);
        std::vector<std::unique_ptr<PayloadNode>> evaluateDraw(int drawCount, CastState& state, bool& wrapped,
                                                               std::size_t recursionDepth = 0);
        // a trigger's payload: a sub-draw of one spell, its costs added to the cast
        void drawTriggerPayload(PayloadNode& node, CastState& state, bool& wrapped, std::size_t recursionDepth);
        // an Add Trigger ("other" with "adds_trigger") was cast: the shot it makes, if any
        std::unique_ptr<PayloadNode> addTrigger(const Other& adder, CastState& state, bool& wrapped,
                                                std::size_t recursionDepth);
        void flattenTree(const std::vector<std::unique_ptr<PayloadNode>>& nodes, const CastState& state);

    public:
        explicit Payload(Turret* turret) : turret(turret) {}

        std::vector<PayloadedSpells>& gatherPayloadedSpells();
        [[nodiscard]] const std::vector<PayloadedSpells>& getPayloadedSpells() const { return toShoot; }
    };
}

#endif //METEORSHIP_PAYLOAD_H
