#ifndef METEORSHIP_MAPSURVEY_H
#define METEORSHIP_MAPSURVEY_H

// What the ship sees, onto the run's map (Run/StarMap.h): the part of space in sight counts as
// explored, what lies in it is remembered as it is now, and a structure is discovered once one
// of its pieces has been in sight.

#include <string>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

namespace ms::engine {
    class World;
}

namespace ms::run {
    class StarMap;

    // how often the main scene looks around, in seconds
    inline constexpr float SurveyEvery = 0.2f;

    // Returns the ids of the structures discovered by it.
    //
    // Bodies that belong to a chunk (ChunkMember) and pickups that stay until they are collected
    // are remembered. What moves faster than a drifting rock, or won't last (loot that fades, a
    // body a script made for a moment), is on the map only while it is in sight: it won't be
    // where it was.
    std::vector<std::string> survey(engine::World& world, StarMap& map, const sf::FloatRect& sight);
}

#endif //METEORSHIP_MAPSURVEY_H
