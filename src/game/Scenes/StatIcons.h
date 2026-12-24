#ifndef METEORSHIP_STATICONS_H
#define METEORSHIP_STATICONS_H

// What the stats screens (the run report, a save file's record) show for a number, an enemy
// kind or a cause of death, and those as the Lua tables their views read (UI_SCREENS.md).

#include <string>
#include <string_view>

#include <SFML/Graphics/Color.hpp>
#include <sol/forward.hpp>

namespace ms {
    class Game;
}

namespace ms::content {
    class Catalog;
}

namespace ms::scenes {
    // "black_hole" -> "Black Hole"
    [[nodiscard]] std::string prettyName(std::string_view id);
    // what a structure is called: its "name", else its id made pretty
    [[nodiscard]] std::string structureName(const content::Catalog& catalog, std::string_view id);

    // what stands for an enemy kind or a cause of death
    struct StatIcon {
        enum class Shape { Sprite, Rock, Hole, Unknown };
        Shape shape = Shape::Unknown;
        std::string sprite; // Sprite: the sprite's name, drawn as big as fits its box
        sf::Color tint = sf::Color::White;
    };

    // a number on a stats screen; it counts up from 0 when it first shows
    struct StatNumber {
        enum class Format { Plain, Time, Distance };
        std::string name; // "SCRAP RECOVERED"
        double value = 0.0;
        Format format = Format::Plain;
        std::string note; // "NEW BEST": after it, once it has counted up
    };

    // a kind of enemy (or what destroyed the ship) and how many times
    struct StatTally {
        std::string name;
        StatIcon icon;
        int count = 0; // the record shows a kind never killed (0) as unknown
    };

    // Names and icons by the ids the counters use (saves/Stats.h): an enemy kind is its name
    // and sprite in its colour; a body kind its bodies.define "name" and "icon" ("rock",
    // "hole" or a sprite) in its "icon_color"; "unknown" and "self" are what they say.
    class StatIcons {
        Game& game;

    public:
        explicit StatIcons(Game& game) : game(game) {}

        [[nodiscard]] StatTally tally(std::string_view id, int count) const;
    };

    // { name, count, icon = { shape = "sprite"|"rock"|"hole"|"unknown", image, tint } }
    [[nodiscard]] sol::table tallyTable(sol::state_view lua, const StatTally& tally);
    // { name, value, format = "plain"|"time"|"distance", note }
    [[nodiscard]] sol::table numberTable(sol::state_view lua, const StatNumber& number);
    // A save file's record for the record view (from 0; nil when there is none): its
    // numbers, ships lost, kills by kind (every enemy kind, never killed ones with 0), what
    // destroyed the ships, its pilots and its last runs.
    [[nodiscard]] sol::object recordTable(Game& game, sol::state_view lua, int index);
}

#endif //METEORSHIP_STATICONS_H
