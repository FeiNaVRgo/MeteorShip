#ifndef METEORSHIP_PILOTCARDS_H
#define METEORSHIP_PILOTCARDS_H

// What the menus show about a pilot (pilots.cards in Lua, UI_SCREENS.md): its portrait and
// ship by sprite name, its ship's numbers as this pilot flies it, what it changes, its
// abilities and kit, and whether the save file has it. The pilot screen and the collection's
// pilot file show it.

#include <optional>
#include <string>
#include <vector>

#include <SFML/Graphics/Color.hpp>

#include "engine/Graphics/AnimatedSprite.h"
#include "game/Scripting/Pilots.h"

namespace ms {
    class Game;
}

namespace ms::engine::utility {
    class AssetManager;
}

namespace ms::scene_logic {
    // how a pilot looks in a small picture: its portrait, else its ship's sprite in the ship's colour
    struct PilotLook {
        std::optional<engine::graphics::AnimatedSprite> image;
        sf::Color tint = sf::Color::White;
    };
    [[nodiscard]] PilotLook pilotLook(const engine::utility::AssetManager& assets, const scripting::PilotInfo& pilot);

    struct PilotCardData {
        struct Number {
            std::string name;  // "HULL"
            std::string value; // "168"
        };
        struct Stat {
            std::string name;  // "FIRE RATE"
            int percent = 0;   // +40 for 1.4 times the standard
        };
        struct Ability {
            std::string key;    // "LShift"; empty when it has none
            std::string name;
            std::string detail; // "12 s cooldown, lasts 4 s"
        };
        scripting::PilotInfo pilot;
        std::string portrait;  // sprite names; empty for none
        std::string ship;
        sf::Color shipTint = sf::Color::White;
        std::string shipName;
        std::vector<Number> shipNumbers;
        std::vector<Stat> stats; // every stat, 0 included
        std::vector<Ability> abilities;
        std::string kit;
        bool locked = false;     // not unlocked in the save file it was made for
    };
    // that pilot's card, locked or not in save file `profile` (from 0; -1: none, all unlocked)
    [[nodiscard]] PilotCardData describePilot(Game& game, scripting::PilotInfo pilot, int profile);
}

#endif //METEORSHIP_PILOTCARDS_H
