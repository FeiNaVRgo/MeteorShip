#ifndef METEORSHIP_REACTOR_H
#define METEORSHIP_REACTOR_H

// The reactor board: sockets with the ship's relics in them, and links between sockets. A relic
// linked to one of its own origin is stronger. The player buys links and more sockets in the
// shop and puts them where they like: a socket anywhere that touches the board.
//
// The board is part of the run (CurrentRun, saved whole by RunSaver). It holds relics by their
// ids; what the ship has is the inventory's to say, and hold() has the board follow it. One in
// no socket is in the hold: it works all the same, it just can't be linked. What the board makes
// of the relics is in their traits' strength, and what its shapes do are traits too (itemTraits).
//
// Spots are on a grid where each has six neighbours. Seen on screen, one step along r is down,
// and one along q is right and half a step up:
//
//   x = q * 0.866, y = r - q / 2

#include <array>
#include <compare>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "game/Content/ShapePower.h"
#include "game/Items/Relic/Relic.h"

namespace ms::inventory {
    class Inventory;
}
namespace ms::ship {
    struct NamedTrait;
}

namespace ms::run {
    struct ReactorSpot {
        int q = 0;
        int r = 0;

        friend auto operator<=>(const ReactorSpot&, const ReactorSpot&) = default;
    };

    // the relics the ship has, and what each is made of
    using RelicOrigins = std::map<std::string, inventory::RelicOrigin, std::less<>>;
    [[nodiscard]] RelicOrigins originsOf(const inventory::Inventory& inventory);

    struct ReactorSocket {
        ReactorSpot at;
        std::string relic; // its id; empty for none
    };

    // between two neighbouring sockets, `a` before `b`
    struct ReactorLink {
        ReactorSpot a;
        ReactorSpot b;

        friend auto operator<=>(const ReactorLink&, const ReactorLink&) = default;
    };
    [[nodiscard]] ReactorLink linkBetween(ReactorSpot one, ReactorSpot other);

    // What linked relics of one origin close in: the area a loop goes around, with nothing of the
    // same loop crossing it. So a link across a square makes two triangles of it.
    struct ReactorShape {
        inventory::RelicOrigin origin = inventory::RelicOrigin::Fire;
        std::vector<ReactorSpot> corners; // once around: 3 for a triangle, 6 for a hexagon...
    };
    // "triangle", "square", "pentagon", "hexagon"; "loop of 7" past that
    [[nodiscard]] std::string shapeName(std::size_t corners);

    // (A plain struct, so a saved run keeps it by its fields' names.)
    struct Reactor {
        static constexpr std::size_t StartSockets = 10;
        static constexpr int Reach = 3;                // the farthest a spot is from the middle
        static constexpr float LinkedStrength = 1.5f;  // of a relic linked to one of its origin
        static constexpr float MorePower = 0.5f;       // see powersOf

        // the first StartSockets are the ship's own: a middle one and three arms
        std::vector<ReactorSocket> sockets = startSockets();
        std::vector<ReactorLink> links;
        std::vector<std::string> inHold; // relics in no socket
        // bought (or had from the start) and not placed yet
        int spareLinks = 1;
        int spareSockets = 0;
        // bought so far: each makes the next dearer
        int linksBought = 0;
        int socketsBought = 0;

        [[nodiscard]] static std::vector<ReactorSocket> startSockets();

        // ---- what is where ----
        [[nodiscard]] const ReactorSocket* socketAt(ReactorSpot spot) const;
        // the socket that relic is in; nullptr when it is in the hold (or isn't the ship's)
        [[nodiscard]] const ReactorSocket* socketOf(std::string_view relic) const;
        [[nodiscard]] bool linked(ReactorSpot one, ReactorSpot other) const;
        // every pair of neighbouring sockets
        [[nodiscard]] std::vector<ReactorLink> linkPlaces() const;
        // every spot a socket could be added at
        [[nodiscard]] std::vector<ReactorSpot> freeSpots() const;
        // one the player added, and could take back
        [[nodiscard]] bool isAdded(ReactorSpot spot) const;

        // ---- arranging it; false, changing nothing, for what can't be done ----
        // The ship has these relics now. One that is new goes in a free socket, next to one of its
        // origin if it can; one that is gone leaves its socket empty. True when anything changed.
        bool hold(const RelicOrigins& relics);
        // into that socket, from wherever it is; one that is there trades places with it
        bool place(std::string_view relic, ReactorSpot spot);
        bool takeOut(std::string_view relic); // into the hold
        // puts a spare link there, or takes the one there back
        bool toggleLink(ReactorSpot one, ReactorSpot other);
        // puts a spare socket there
        bool addSocket(ReactorSpot spot);
        // Takes an added socket back, and the links at it; its relic goes to the hold. Not one that
        // others hang on.
        bool removeSocket(ReactorSpot spot);

        // ---- what they cost ----
        [[nodiscard]] int linkPrice() const { return 40 + 10 * linksBought; }
        [[nodiscard]] int socketPrice() const { return 80 + 40 * socketsBought; }

        // ---- what it makes of the relics ----
        [[nodiscard]] bool isStrengthened(std::string_view relic, const RelicOrigins& relics) const;
        // LinkedStrength or 1, however many it is linked to
        [[nodiscard]] float strengthOf(std::string_view relic, const RelicOrigins& relics) const;
        // the origin that link joins, or nullopt when its ends differ (or one is empty)
        [[nodiscard]] std::optional<inventory::RelicOrigin> joins(const ReactorLink& link, const RelicOrigins& relics) const;
        // every closed shape, in no particular order
        [[nodiscard]] std::vector<ReactorShape> shapes(const RelicOrigins& relics) const;
    };

    // a power the shapes give the ship, as strong as they make it
    struct GivenPower {
        const content::ShapePower* power = nullptr;
        float strength = 1.f;
    };

    // What those shapes give of those powers, in their order. A shape gives its origin's powers for
    // as many corners as it has or fewer. The first to give one gives it whole; every other adds
    // MorePower to it. So does every corner past the biggest power the shape has, to that power: a
    // pentagon has the square's, half as strong again.
    [[nodiscard]] std::vector<GivenPower> powersOf(const std::vector<ReactorShape>& shapes,
                                                   const std::vector<content::ShapePower>& powers);

    // What the ship's items do for it (items::traitsIn), each relic as strong as the board makes it,
    // then the powers of the shapes that are closed ("shape:fire_triangle").
    [[nodiscard]] std::vector<ship::NamedTrait> itemTraits(const inventory::Inventory& inventory, const Reactor& reactor,
                                                           const std::vector<content::ShapePower>& powers);
}

#endif //METEORSHIP_REACTOR_H
