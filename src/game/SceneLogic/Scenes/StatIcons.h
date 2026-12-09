#ifndef METEORSHIP_STATICONS_H
#define METEORSHIP_STATICONS_H

#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "engine/Graphics/AnimatedSprite.h"
#include "game/UI/UiViews.h"

namespace ms {
    class Game;
}

namespace ms::scene_logic::scenes {
    // "black_hole" -> "Black Hole"
    [[nodiscard]] std::string prettyName(std::string_view id);

    // Names and icons for the stats screens (the run report, a save file's record), by the
    // ids the counters use (saves/Stats.h): an enemy kind is its name and sprite in its
    // colour; a body kind its bodies.define "name" and "icon" ("rock", "hole" or a sprite)
    // in its "icon_color"; "unknown" and "self" are what they say. It keeps the sprites it
    // hands out, so a tally stays drawable as long as this does (until clear()).
    class StatIcons {
        Game& game;
        std::map<std::string, engine::graphics::AnimatedSprite, std::less<>> sprites;

        [[nodiscard]] const sf::Sprite* spriteNamed(std::string_view name);

    public:
        explicit StatIcons(Game& game) : game(game) {}

        [[nodiscard]] ui::StatTally tally(std::string_view id, int count);
        void clear() { sprites.clear(); }
    };
}

#endif //METEORSHIP_STATICONS_H
