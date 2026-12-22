// The reactor board (game/Run/Reactor.h): where sockets and links go and what they cost, how it
// follows what the ship holds, what a link does for its relics, the shapes that are closed, and
// that a saved run has the same board. On screen it is scripts/lua/ui/reactor.lua.

#include "TestFramework.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include <boost/json.hpp>

#include "engine/Saves/Serialization.h"
#include "game/Run/Reactor.h"

using namespace ms;
using inventory::RelicOrigin;
using run::Reactor;
using run::ReactorSpot;
using run::RelicOrigins;

namespace {
    constexpr ReactorSpot Middle{0, 0};
    // the arm that points up: next to the middle, and the two that make a triangle with it
    constexpr ReactorSpot Up{0, -1}, UpTip{0, -2}, UpSide{1, -1};
    constexpr ReactorSpot Right{1, 1}; // the next arm's, next to the middle
    constexpr ReactorSpot Between{1, 0}; // between those two arms: free at the start

    // six around the middle, in order
    constexpr std::array<ReactorSpot, 6> Ring{{{1, 0}, {1, 1}, {0, 1}, {-1, 0}, {-1, -1}, {0, -1}}};

    // a board with plenty to build with, and nothing on it
    Reactor workshop() {
        Reactor reactor;
        reactor.spareLinks = 100;
        reactor.spareSockets = 100;
        return reactor;
    }

    // relics of one origin in those sockets (added where there is none), named by their number
    void fill(Reactor& reactor, RelicOrigins& relics, const RelicOrigin origin, const std::vector<ReactorSpot>& spots) {
        for (const auto spot : spots) {
            const auto name = "r" + std::to_string(relics.size());
            relics.emplace(name, origin);
            if (!reactor.socketAt(spot)) CHECK(reactor.addSocket(spot));
            (void)reactor.hold(relics);
            CHECK(reactor.place(name, spot) || reactor.socketOf(name)->at == spot);
        }
    }

    // links them one after another, and the last to the first
    void linkAround(Reactor& reactor, const std::vector<ReactorSpot>& spots) {
        for (std::size_t i = 0; i < spots.size(); ++i) CHECK(reactor.toggleLink(spots[i], spots[(i + 1) % spots.size()]));
    }

    // how many corners each closed shape has, the smallest first: "3 3 6"
    std::string cornersOf(const Reactor& reactor, const RelicOrigins& relics) {
        std::vector<std::size_t> corners;
        for (const auto& shape : reactor.shapes(relics)) corners.push_back(shape.corners.size());
        std::ranges::sort(corners);
        std::string text;
        for (const auto count : corners) text += (text.empty() ? "" : " ") + std::to_string(count);
        return text;
    }
}

TEST(the_reactor_starts_as_a_middle_and_three_arms) {
    const Reactor reactor;
    CHECK(reactor.sockets.size() == Reactor::StartSockets && reactor.linkPlaces().size() == 12);
    CHECK(reactor.socketAt(Middle) && reactor.socketAt(Up) && !reactor.socketAt(Between));
    CHECK(std::ranges::all_of(reactor.sockets, [](const run::ReactorSocket& socket) { return socket.relic.empty(); }));
    // each arm is a triangle of its own: three places in it, and one to the middle
    const auto places = reactor.linkPlaces();
    const auto touching = [&](const ReactorSpot spot) {
        return std::ranges::count_if(places, [&](const run::ReactorLink& link) { return link.a == spot || link.b == spot; });
    };
    CHECK(touching(Middle) == 3 && touching(Up) == 3 && touching(UpTip) == 2 && touching(UpSide) == 2);
}

TEST(the_board_follows_the_relics_the_ship_has) {
    Reactor reactor;
    RelicOrigins relics{{"ember", RelicOrigin::Fire}};
    CHECK(reactor.hold(relics) && !reactor.hold(relics)); // (nothing new the second time)
    CHECK(reactor.socketOf("ember") && reactor.socketOf("ember")->at == Middle);
    // a new one goes next to one of its origin, another anywhere that is free
    relics.emplace("halo", RelicOrigin::Holy);
    relics.emplace("lung", RelicOrigin::Fire);
    CHECK(reactor.place("ember", Right) && reactor.hold(relics));
    const auto next = reactor.socketOf("lung")->at;
    CHECK(std::ranges::any_of(reactor.linkPlaces(), [&](const run::ReactorLink& link) { return link == run::linkBetween(Right, next); }));
    CHECK(reactor.socketOf("halo"));

    // one the player took off the board stays off it
    CHECK(reactor.takeOut("halo") && !reactor.socketOf("halo") && reactor.inHold == std::vector<std::string>{"halo"});
    CHECK(!reactor.hold(relics) && !reactor.socketOf("halo"));
    // gone from the ship, gone from the board
    relics.erase("halo");
    relics.erase("lung");
    CHECK(reactor.hold(relics) && reactor.inHold.empty() && !reactor.socketOf("lung") && reactor.socketOf("ember"));

    // more than there are sockets: the rest are in the hold
    for (int i = 0; i < 12; ++i) relics.emplace("more" + std::to_string(i), RelicOrigin::Storm);
    CHECK(reactor.hold(relics) && reactor.inHold.size() == 3);
}

TEST(relics_trade_places_on_the_board) {
    Reactor reactor;
    const RelicOrigins relics{{"a", RelicOrigin::Fire}, {"b", RelicOrigin::Water}, {"c", RelicOrigin::Holy}};
    (void)reactor.hold(relics);
    CHECK(reactor.place("a", UpTip) && reactor.place("b", UpSide));
    CHECK(reactor.place("a", UpSide)); // swapped
    CHECK(reactor.socketOf("a")->at == UpSide && reactor.socketOf("b")->at == UpTip);
    // from the hold onto one in a socket: that one goes to the hold
    CHECK(reactor.takeOut("c") && reactor.place("c", UpTip));
    CHECK(reactor.socketOf("c")->at == UpTip && reactor.inHold == std::vector<std::string>{"b"});
    // by the text in its own socket
    CHECK(reactor.place(reactor.socketAt(UpTip)->relic, Middle) && reactor.socketOf("c")->at == Middle);
    CHECK(!reactor.place("c", Middle) && !reactor.place("nobody", Middle) && !reactor.place("", Middle) && !reactor.place("a", Between));
    CHECK(!reactor.takeOut("b") && !reactor.takeOut("") && !reactor.takeOut("nobody"));
}

TEST(links_go_between_neighbours_while_there_are_spare_ones) {
    Reactor reactor;
    CHECK(reactor.spareLinks == 1);
    CHECK(!reactor.toggleLink(Middle, UpTip) && !reactor.toggleLink(Middle, Between) && !reactor.toggleLink(Up, Up));
    CHECK(reactor.toggleLink(Middle, Up) && reactor.linked(Up, Middle) && reactor.spareLinks == 0);
    CHECK(!reactor.toggleLink(Up, UpTip)); // none left
    CHECK(reactor.toggleLink(Up, Middle) && !reactor.linked(Middle, Up) && reactor.spareLinks == 1); // taken back
}

TEST(sockets_go_anywhere_that_touches_the_board) {
    Reactor reactor;
    CHECK(!reactor.addSocket(Between)); // there is none to add
    reactor.spareSockets = 3;
    CHECK(!reactor.addSocket({3, 0}) && !reactor.addSocket(Middle)); // in the air; where there is one
    CHECK(reactor.addSocket(Between) && reactor.isAdded(Between) && !reactor.isAdded(Middle));
    CHECK(reactor.linkPlaces().size() == 16); // the middle, both arms, and the tip beside it
    CHECK(std::ranges::none_of(reactor.freeSpots(), [&](const ReactorSpot spot) { return reactor.socketAt(spot) != nullptr; }));

    // taken back with the links at it, its relic in the hold
    (void)reactor.hold({{"a", RelicOrigin::Fire}});
    CHECK(reactor.place("a", Between) && reactor.toggleLink(Between, Up));
    const int spare = reactor.spareSockets;
    CHECK(reactor.removeSocket(Between) && !reactor.socketAt(Between) && reactor.links.empty() && reactor.spareLinks == 1);
    CHECK(reactor.spareSockets == spare + 1 && reactor.inHold == std::vector<std::string>{"a"});
    CHECK(!reactor.removeSocket(Middle) && !reactor.removeSocket(Between)); // the ship's own; and no socket

    // one that others hang on stays
    auto chain = workshop();
    CHECK(chain.addSocket({2, 0}) && chain.addSocket({3, 0}));
    CHECK(!chain.removeSocket({2, 0}) && chain.removeSocket({3, 0}) && chain.removeSocket({2, 0}));
    CHECK(chain.sockets.size() == Reactor::StartSockets);
}

TEST(the_board_can_be_built_to_its_edge_and_no_farther) {
    auto reactor = workshop();
    for (auto spots = reactor.freeSpots(); !spots.empty(); spots = reactor.freeSpots()) CHECK(reactor.addSocket(spots.front()));
    CHECK(reactor.sockets.size() == 37);
    CHECK(!reactor.addSocket({4, 0}) && !reactor.addSocket({0, -4}) && !reactor.addSocket({-3, 1}));
}

TEST(each_link_and_socket_is_dearer_than_the_last) {
    Reactor reactor;
    for (int i = 0; i < 5; ++i) {
        const int link = reactor.linkPrice(), socket = reactor.socketPrice();
        ++reactor.linksBought;
        ++reactor.socketsBought;
        CHECK(reactor.linkPrice() > link && reactor.socketPrice() > socket && link > 0 && socket > 0);
    }
}

TEST(a_link_strengthens_relics_of_one_origin_once) {
    auto reactor = workshop();
    RelicOrigins relics;
    fill(reactor, relics, RelicOrigin::Fire, {Up, UpTip, UpSide}); // r0 r1 r2
    fill(reactor, relics, RelicOrigin::Water, {Middle});           // r3
    CHECK(reactor.strengthOf("r0", relics) == 1.f);
    CHECK(reactor.toggleLink(Up, Middle)); // different origins
    CHECK(reactor.strengthOf("r0", relics) == 1.f && reactor.strengthOf("r3", relics) == 1.f);
    CHECK(reactor.toggleLink(Up, UpTip));
    CHECK(reactor.strengthOf("r0", relics) == Reactor::LinkedStrength && reactor.strengthOf("r1", relics) == Reactor::LinkedStrength);
    CHECK(reactor.toggleLink(Up, UpSide)); // a second one makes it no stronger
    CHECK(reactor.strengthOf("r0", relics) == Reactor::LinkedStrength);
    // moved away, or into the hold
    CHECK(reactor.takeOut("r1") && reactor.strengthOf("r1", relics) == 1.f && reactor.isStrengthened("r0", relics));
    CHECK(reactor.strengthOf("nobody", relics) == 1.f && reactor.strengthOf("", relics) == 1.f);
}

TEST(a_shape_is_what_a_loop_of_one_origin_closes_in) {
    // an arm is a triangle, once all three links are there
    auto reactor = workshop();
    RelicOrigins relics;
    fill(reactor, relics, RelicOrigin::Fire, {Up, UpTip, UpSide});
    CHECK(reactor.toggleLink(Up, UpTip) && reactor.toggleLink(UpTip, UpSide) && reactor.shapes(relics).empty());
    CHECK(reactor.toggleLink(UpSide, Up) && cornersOf(reactor, relics) == "3");
    CHECK(reactor.shapes(relics)[0].origin == RelicOrigin::Fire);
    // a link hanging on it is no part of it, and one relic of another origin opens it
    fill(reactor, relics, RelicOrigin::Fire, {Middle});
    CHECK(reactor.toggleLink(Up, Middle) && cornersOf(reactor, relics) == "3");
    fill(reactor, relics, RelicOrigin::Water, {UpTip});
    CHECK(reactor.shapes(relics).empty());
}

TEST(a_link_across_a_shape_makes_two) {
    auto reactor = workshop();
    RelicOrigins relics;
    fill(reactor, relics, RelicOrigin::Water, {Middle, Up, Between, Right});
    linkAround(reactor, {Middle, Up, Between, Right});
    CHECK(cornersOf(reactor, relics) == "4");
    CHECK(reactor.toggleLink(Middle, Between) && cornersOf(reactor, relics) == "3 3");
}

TEST(a_ring_is_a_hexagon_and_filled_in_it_is_six_triangles) {
    auto reactor = workshop();
    RelicOrigins relics;
    fill(reactor, relics, RelicOrigin::Cosmic, {Ring.begin(), Ring.end()});
    linkAround(reactor, {Ring.begin(), Ring.end()});
    CHECK(cornersOf(reactor, relics) == "6");
    fill(reactor, relics, RelicOrigin::Cosmic, {Middle});
    CHECK(cornersOf(reactor, relics) == "6"); // in the middle, but not linked
    CHECK(reactor.toggleLink(Middle, Ring[0]) && cornersOf(reactor, relics) == "6"); // hanging inside it
    CHECK(reactor.toggleLink(Middle, Ring[3]) && cornersOf(reactor, relics) == "5 5");
    for (const std::size_t i : {1, 2, 4, 5}) CHECK(reactor.toggleLink(Middle, Ring[i]));
    CHECK(cornersOf(reactor, relics) == "3 3 3 3 3 3");
}

TEST(every_shape_counts_whatever_its_origin) {
    auto reactor = workshop();
    RelicOrigins relics;
    fill(reactor, relics, RelicOrigin::Fire, {Up, UpTip, UpSide});
    fill(reactor, relics, RelicOrigin::Fire, {Right, {2, 2}, {1, 2}}); // the next arm
    fill(reactor, relics, RelicOrigin::Holy, {{-1, 0}, {-2, 0}, {-2, -1}}); // and the last
    linkAround(reactor, {Up, UpTip, UpSide});
    linkAround(reactor, {Right, {2, 2}, {1, 2}});
    linkAround(reactor, {{-1, 0}, {-2, 0}, {-2, -1}});
    CHECK(cornersOf(reactor, relics) == "3 3 3");
    CHECK(std::ranges::count(reactor.shapes(relics), RelicOrigin::Fire, &run::ReactorShape::origin) == 2);

    // everything there is, of one origin and all linked: nothing but the small triangles
    auto full = workshop();
    RelicOrigins all;
    for (auto spots = full.freeSpots(); !spots.empty(); spots = full.freeSpots()) CHECK(full.addSocket(spots.front()));
    for (std::size_t i = 0; i < full.sockets.size(); ++i) all.emplace("x" + std::to_string(i), RelicOrigin::Storm);
    (void)full.hold(all);
    for (const auto& place : full.linkPlaces()) CHECK(full.toggleLink(place.a, place.b));
    CHECK(full.linkPlaces().size() == 90 && full.shapes(all).size() == 54);
    CHECK(std::ranges::all_of(full.shapes(all), [](const run::ReactorShape& shape) { return shape.corners.size() == 3; }));
}

TEST(shapes_go_by_their_corners) {
    CHECK(run::shapeName(3) == "triangle" && run::shapeName(4) == "square" && run::shapeName(5) == "pentagon");
    CHECK(run::shapeName(6) == "hexagon" && run::shapeName(9) == "loop of 9");
}

TEST(a_saved_run_has_the_same_board) {
    auto reactor = workshop();
    RelicOrigins relics;
    fill(reactor, relics, RelicOrigin::Water, {Middle, Up, Between, Right});
    linkAround(reactor, {Middle, Up, Between, Right});
    relics.emplace("held", RelicOrigin::Holy);
    CHECK(reactor.hold(relics) && reactor.takeOut("held"));
    reactor.linksBought = 7;
    reactor.socketsBought = 2;

    const auto text = boost::json::serialize(engine::saves::encode(reactor));
    auto back = engine::saves::decode<Reactor>(boost::json::parse(text));
    CHECK(boost::json::serialize(engine::saves::encode(back)) == text);
    CHECK(back.sockets.size() == reactor.sockets.size() && back.links == reactor.links && back.isAdded(Between));
    CHECK(back.inHold == reactor.inHold && back.linkPrice() == reactor.linkPrice() && back.socketPrice() == reactor.socketPrice());
    CHECK(cornersOf(back, relics) == "4");
    CHECK(!back.hold(relics)); // nothing moves by being loaded
}
