#ifndef METEORSHIP_UIVIEWS_H
#define METEORSHIP_UIVIEWS_H

// The run's readings the HUD shows: the run scene gathers them and Ui::hudData writes them
// into the HUD view's model (UiHudData.cpp).

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Color.hpp>

#include "game/Inventory/Inventory.h"
#include "game/SceneLogic/RunStats.h"

namespace ms::screens {
    // "m:ss"
    [[nodiscard]] std::string formatTime(float seconds);

    // ---- a run -------------------------------------------------------------------------

    // the ship's hull
    struct HullReading {
        float current = 0.f;
        float max = 0.f;
        bool dead = false;
        bool present = false; // false while there is no ship

        [[nodiscard]] float fraction() const { return max > 0.f ? current / max : 0.f; }
        // nothing to repair (also when there is no ship)
        [[nodiscard]] bool full() const { return !present || dead || current >= max; }
    };

    // one of the pilot's abilities
    struct AbilityReading {
        std::string name;
        std::string key;        // "LShift"; empty when it has none
        float readiness = 1.f;  // 1 when ready, 0 right after a use
        float remaining = 0.f;  // seconds until it is ready
        float active = 0.f;     // seconds it still runs (its duration); 0 when it isn't running
    };

    // what the always-on HUD shows: turrets (sprite, aim, mana), hull, abilities, wave and
    // score (Ui::hudData writes it into the table assets/screens/hud.xml reads)
    struct CombatHudView {
        HullReading hull;
        const scene_logic::RunStats& stats;
        const inventory::Inventory& inventory;
        std::span<const AbilityReading> abilities;
        std::span<const std::string> news; // "UNLOCKED spell: Arc Lance", newest last
        int wave = 0;                      // 0 before the first
        std::string waveNote;              // "next in 6s", "shop open"; empty while one is on
        int bestScore = 0;
        int scrap = 0;
        bool loadoutOpen = false; // the turret strip makes way for the loadout panel
        float loadoutRight = 0.f; // the loadout panel's right edge, 0 while it isn't there
    };
}

#endif //METEORSHIP_UIVIEWS_H
