#ifndef METEORSHIP_SHIPSTATS_H
#define METEORSHIP_SHIPSTATS_H

// The stats a pilot or an item changes the ship with, as multipliers (1 = no change, 1.2 = 20%
// more). A new stat is a field here and a line in ShipStatList, which is where everything that
// goes through them looks: a pilot's "stats" in Lua, an item's in its file, the pilot's card.
// What the stat then does is where it is used (Ship/Traits.h: valuesWith, statsOf).

#include <algorithm>
#include <array>
#include <string_view>

namespace ms::ship {
    struct ShipStats {
        // ---- what the ship itself is made of ----
        float hull = 1.f;        // its health
        float speed = 1.f;       // its thrust (both ways) and top speed
        float handling = 1.f;    // how fast it turns
        float pickupRange = 1.f; // how far it picks things up, pulls them in and reaches with E
        float magnet = 1.f;      // how far it pulls scrap in, on top of that
        // ---- what is asked for whenever it matters ----
        float damage = 1.f;       // what the ship's shots, blasts and ramming deal
        float fireRate = 1.f;     // how fast its turrets' cast delay and recharge run out
        float manaRecharge = 1.f; // how fast its turrets' mana fills up
        float scrapGain = 1.f;    // scrap it gets for every piece it picks up
        float bargain = 1.f;      // how much less the shop asks: 10% at 1.1

        // both at once: 1.2 and 1.5 make 1.8
        ShipStats& operator*=(const ShipStats& other);
        // This much of the good they do: at 1.5, +20% is +30%. What they make worse only gets less,
        // with a strength under 1: at 1.5, -20% stays -20%.
        [[nodiscard]] ShipStats at(float strength) const;

        friend bool operator==(const ShipStats&, const ShipStats&) = default;
    };

    struct ShipStatInfo {
        std::string_view name;  // in Lua and JSON
        std::string_view label; // on a card
        float ShipStats::* value;
    };

    // every stat, in the order cards show them
    inline constexpr std::array ShipStatList{
        ShipStatInfo{"hull", "HULL", &ShipStats::hull},
        ShipStatInfo{"speed", "SPEED", &ShipStats::speed},
        ShipStatInfo{"handling", "HANDLING", &ShipStats::handling},
        ShipStatInfo{"damage", "DAMAGE", &ShipStats::damage},
        ShipStatInfo{"fire_rate", "FIRE RATE", &ShipStats::fireRate},
        ShipStatInfo{"mana_recharge", "MANA", &ShipStats::manaRecharge},
        ShipStatInfo{"scrap_gain", "SCRAP", &ShipStats::scrapGain},
        ShipStatInfo{"bargain", "BARGAIN", &ShipStats::bargain},
        ShipStatInfo{"pickup_range", "REACH", &ShipStats::pickupRange},
        ShipStatInfo{"magnet", "MAGNET", &ShipStats::magnet},
    };
    static_assert(sizeof(ShipStats) == ShipStatList.size() * sizeof(float), "a stat is missing from ShipStatList");

    // the stat of that name; nullptr when there is none
    [[nodiscard]] constexpr const ShipStatInfo* findShipStat(const std::string_view name) {
        const auto found = std::ranges::find(ShipStatList, name, &ShipStatInfo::name);
        return found == ShipStatList.end() ? nullptr : &*found;
    }

    inline ShipStats& ShipStats::operator*=(const ShipStats& other) {
        for (const auto& stat : ShipStatList) this->*stat.value *= other.*stat.value;
        return *this;
    }

    inline ShipStats ShipStats::at(const float strength) const {
        if (strength == 1.f) return *this; // to the last digit
        ShipStats changed;
        for (const auto& stat : ShipStatList) {
            const float change = this->*stat.value - 1.f;
            changed.*stat.value = std::max(0.f, 1.f + change * (change > 0.f ? strength : std::min(strength, 1.f)));
        }
        return changed;
    }
}

#endif //METEORSHIP_SHIPSTATS_H
