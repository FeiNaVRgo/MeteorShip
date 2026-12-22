#include "game/Run/Reactor.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

#include "game/Inventory/Inventory.h"
#include "game/Items/ItemTraits.h"
#include "game/Ship/Traits.h"

namespace ms::run {
    namespace {
        // the six ways out of a spot, in order around it (clockwise on screen)
        constexpr std::array<ReactorSpot, 6> Ways{{{1, 0}, {1, 1}, {0, 1}, {-1, 0}, {-1, -1}, {0, -1}}};

        ReactorSpot step(const ReactorSpot from, const std::size_t way) { return {from.q + Ways[way].q, from.r + Ways[way].r}; }

        int fromMiddle(const ReactorSpot spot) { return std::max({std::abs(spot.q), std::abs(spot.r), std::abs(spot.q - spot.r)}); }

        bool areNeighbours(const ReactorSpot one, const ReactorSpot other) {
            return std::ranges::contains(Ways, ReactorSpot{other.q - one.q, other.r - one.r});
        }

        // the sockets that can be walked to from the middle one, going from neighbour to neighbour
        std::set<ReactorSpot> reachable(const std::vector<ReactorSocket>& sockets) {
            std::set<ReactorSpot> all, reached;
            for (const auto& socket : sockets) all.insert(socket.at);
            std::vector<ReactorSpot> next{ReactorSpot{}};
            while (!next.empty()) {
                const auto at = next.back();
                next.pop_back();
                if (!all.contains(at) || !reached.insert(at).second) continue;
                for (std::size_t way = 0; way < Ways.size(); ++way) next.push_back(step(at, way));
            }
            return reached;
        }

        // whether there is a way from one end of the link to the other without it
        bool isInALoop(const std::set<ReactorLink>& links, const ReactorLink& link) {
            std::set<ReactorSpot> reached;
            std::vector<ReactorSpot> next{link.a};
            while (!next.empty()) {
                const auto at = next.back();
                next.pop_back();
                if (at == link.b) return true;
                if (!reached.insert(at).second) continue;
                for (std::size_t way = 0; way < Ways.size(); ++way) {
                    const auto along = linkBetween(at, step(at, way));
                    if (along != link && links.contains(along)) next.push_back(step(at, way));
                }
            }
            return false;
        }

        // The areas those links close in. Every link is walked along in both directions, always
        // turning as far right as it goes: that goes once around the area on its right. Around an
        // area it turns right all in all, around the outside left.
        std::vector<std::vector<ReactorSpot>> closedAreas(std::set<ReactorLink> links) {
            // links in no loop close nothing in
            std::erase_if(links, [all = links](const ReactorLink& link) { return !isInALoop(all, link); });
            std::vector<std::vector<ReactorSpot>> areas;
            std::set<std::pair<ReactorSpot, std::size_t>> walked;
            for (const auto& link : links) {
                for (const auto start : {link.a, link.b}) {
                    const auto other = start == link.a ? link.b : link.a;
                    auto way = static_cast<std::size_t>(
                        std::ranges::find(Ways, ReactorSpot{other.q - start.q, other.r - start.r}) - Ways.begin());
                    auto at = start;
                    int turned = 0;
                    std::vector<ReactorSpot> corners;
                    while (walked.insert({at, way}).second) {
                        corners.push_back(at);
                        at = step(at, way);
                        for (const int turn : {2, 1, 0, -1, -2}) {
                            const auto next = (way + Ways.size() + static_cast<std::size_t>(turn + 6)) % Ways.size();
                            if (!links.contains(linkBetween(at, step(at, next)))) continue;
                            turned += turn;
                            way = next;
                            break;
                        }
                    }
                    if (turned > 0) areas.push_back(std::move(corners));
                }
            }
            return areas;
        }
    }

    RelicOrigins originsOf(const inventory::Inventory& inventory) {
        RelicOrigins origins;
        for (const auto& relic : inventory.slots<inventory::Relic>()) {
            if (relic) origins.emplace(relic->getId(), relic->getOrigin());
        }
        return origins;
    }

    ReactorLink linkBetween(const ReactorSpot one, const ReactorSpot other) {
        return one < other ? ReactorLink{one, other} : ReactorLink{other, one};
    }

    std::string shapeName(const std::size_t corners) {
        constexpr std::array<std::string_view, 4> names{"triangle", "square", "pentagon", "hexagon"};
        if (corners >= 3 && corners - 3 < names.size()) return std::string(names[corners - 3]);
        return "loop of " + std::to_string(corners);
    }

    std::vector<ReactorSocket> Reactor::startSockets() {
        // the middle, then each arm: the one next to the middle, and two that make a triangle with it
        std::vector<ReactorSocket> sockets;
        for (const auto spot : {ReactorSpot{0, 0}, {0, -1}, {0, -2}, {1, -1}, {1, 1}, {2, 2}, {1, 2}, {-1, 0}, {-2, 0}, {-2, -1}}) {
            sockets.push_back({.at = spot, .relic = {}});
        }
        return sockets;
    }

    const ReactorSocket* Reactor::socketAt(const ReactorSpot spot) const {
        const auto found = std::ranges::find(sockets, spot, &ReactorSocket::at);
        return found == sockets.end() ? nullptr : &*found;
    }

    const ReactorSocket* Reactor::socketOf(const std::string_view relic) const {
        if (relic.empty()) return nullptr;
        const auto found = std::ranges::find(sockets, relic, &ReactorSocket::relic);
        return found == sockets.end() ? nullptr : &*found;
    }

    bool Reactor::linked(const ReactorSpot one, const ReactorSpot other) const {
        return std::ranges::contains(links, linkBetween(one, other));
    }

    std::vector<ReactorLink> Reactor::linkPlaces() const {
        std::vector<ReactorLink> places;
        for (const auto& socket : sockets) {
            for (std::size_t way = 0; way < Ways.size(); ++way) {
                const auto other = step(socket.at, way);
                if (socket.at < other && socketAt(other)) places.push_back({socket.at, other});
            }
        }
        return places;
    }

    std::vector<ReactorSpot> Reactor::freeSpots() const {
        std::set<ReactorSpot> spots;
        for (const auto& socket : sockets) {
            for (std::size_t way = 0; way < Ways.size(); ++way) {
                const auto spot = step(socket.at, way);
                if (fromMiddle(spot) <= Reach && !socketAt(spot)) spots.insert(spot);
            }
        }
        return {spots.begin(), spots.end()};
    }

    bool Reactor::isAdded(const ReactorSpot spot) const {
        const auto* socket = socketAt(spot);
        return socket && socket - sockets.data() >= static_cast<std::ptrdiff_t>(StartSockets);
    }

    bool Reactor::hold(const RelicOrigins& relics) {
        bool changed = std::erase_if(inHold, [&](const std::string& relic) { return !relics.contains(relic); }) > 0;
        for (auto& socket : sockets) {
            if (socket.relic.empty() || relics.contains(socket.relic)) continue;
            socket.relic.clear();
            changed = true;
        }
        for (const auto& [relic, origin] : relics) {
            if (socketOf(relic) || std::ranges::contains(inHold, relic)) continue;
            changed = true;
            const auto isFree = [](const ReactorSocket& socket) { return socket.relic.empty(); };
            const auto hasItsOwnNextToIt = [&](const ReactorSocket& socket) {
                return isFree(socket) && std::ranges::any_of(sockets, [&](const ReactorSocket& other) {
                    const auto found = relics.find(other.relic);
                    return areNeighbours(socket.at, other.at) && found != relics.end() && found->second == origin;
                });
            };
            auto found = std::ranges::find_if(sockets, hasItsOwnNextToIt);
            if (found == sockets.end()) found = std::ranges::find_if(sockets, isFree);
            if (found != sockets.end()) found->relic = relic;
            else inHold.push_back(relic);
        }
        return changed;
    }

    bool Reactor::place(const std::string_view relic, const ReactorSpot spot) {
        const auto target = std::ranges::find(sockets, spot, &ReactorSocket::at);
        if (relic.empty() || target == sockets.end() || target->relic == relic) return false;
        const std::string placed(relic); // (it may be the very text in a socket)
        const auto from = std::ranges::find(sockets, placed, &ReactorSocket::relic);
        const auto held = std::ranges::find(inHold, placed);
        if (from == sockets.end() && held == inHold.end()) return false;
        auto displaced = std::exchange(target->relic, placed);
        if (from != sockets.end()) {
            from->relic = std::move(displaced);
        } else {
            inHold.erase(held);
            if (!displaced.empty()) inHold.push_back(std::move(displaced));
        }
        return true;
    }

    bool Reactor::takeOut(const std::string_view relic) {
        if (relic.empty()) return false;
        const auto found = std::ranges::find(sockets, relic, &ReactorSocket::relic);
        if (found == sockets.end()) return false;
        inHold.push_back(std::exchange(found->relic, {}));
        return true;
    }

    bool Reactor::toggleLink(const ReactorSpot one, const ReactorSpot other) {
        const auto link = linkBetween(one, other);
        if (std::erase(links, link) > 0) {
            ++spareLinks;
            return true;
        }
        if (spareLinks <= 0 || !areNeighbours(one, other) || !socketAt(one) || !socketAt(other)) return false;
        --spareLinks;
        links.push_back(link);
        return true;
    }

    bool Reactor::addSocket(const ReactorSpot spot) {
        if (spareSockets <= 0 || !std::ranges::contains(freeSpots(), spot)) return false;
        --spareSockets;
        sockets.push_back({.at = spot, .relic = {}});
        return true;
    }

    bool Reactor::removeSocket(const ReactorSpot spot) {
        if (!isAdded(spot)) return false;
        auto rest = sockets;
        std::erase_if(rest, [spot](const ReactorSocket& socket) { return socket.at == spot; });
        if (reachable(rest).size() != rest.size()) return false; // others would hang in the air
        (void)takeOut(socketAt(spot)->relic);
        sockets = std::move(rest);
        spareLinks += static_cast<int>(std::erase_if(links, [spot](const ReactorLink& link) { return link.a == spot || link.b == spot; }));
        ++spareSockets;
        return true;
    }

    std::optional<inventory::RelicOrigin> Reactor::joins(const ReactorLink& link, const RelicOrigins& relics) const {
        const auto originAt = [&](const ReactorSpot spot) -> std::optional<inventory::RelicOrigin> {
            const auto* socket = socketAt(spot);
            const auto found = socket ? relics.find(socket->relic) : relics.end();
            return found == relics.end() ? std::nullopt : std::optional(found->second);
        };
        const auto origin = originAt(link.a);
        return origin == originAt(link.b) ? origin : std::nullopt;
    }

    bool Reactor::isStrengthened(const std::string_view relic, const RelicOrigins& relics) const {
        const auto* socket = socketOf(relic);
        return socket && std::ranges::any_of(links, [&](const ReactorLink& link) {
            return (link.a == socket->at || link.b == socket->at) && joins(link, relics);
        });
    }

    float Reactor::strengthOf(const std::string_view relic, const RelicOrigins& relics) const {
        return isStrengthened(relic, relics) ? LinkedStrength : 1.f;
    }

    std::vector<ReactorShape> Reactor::shapes(const RelicOrigins& relics) const {
        std::map<inventory::RelicOrigin, std::set<ReactorLink>> joined;
        for (const auto& link : links) {
            if (const auto origin = joins(link, relics)) joined[*origin].insert(link);
        }
        std::vector<ReactorShape> shapes;
        for (auto& [origin, all] : joined) {
            for (auto& corners : closedAreas(std::move(all))) shapes.push_back({.origin = origin, .corners = std::move(corners)});
        }
        return shapes;
    }

    std::vector<GivenPower> powersOf(const std::vector<ReactorShape>& shapes, const std::vector<content::ShapePower>& powers) {
        // how often each is given
        std::vector<int> times(powers.size(), 0);
        for (const auto& shape : shapes) {
            const int corners = static_cast<int>(shape.corners.size());
            std::optional<std::size_t> biggest;
            for (std::size_t i = 0; i < powers.size(); ++i) {
                if (powers[i].origin != shape.origin || powers[i].corners > corners) continue;
                ++times[i];
                if (!biggest || powers[i].corners > powers[*biggest].corners) biggest = i;
            }
            if (biggest) times[*biggest] += corners - powers[*biggest].corners;
        }
        std::vector<GivenPower> given;
        for (std::size_t i = 0; i < powers.size(); ++i) {
            if (times[i] > 0) given.push_back({&powers[i], 1.f + Reactor::MorePower * static_cast<float>(times[i] - 1)});
        }
        return given;
    }

    std::vector<ship::NamedTrait> itemTraits(const inventory::Inventory& inventory, const Reactor& reactor,
                                             const std::vector<content::ShapePower>& powers) {
        const auto origins = originsOf(inventory);
        auto traits = items::traitsIn(inventory);
        const auto prefix = std::string(inventory::nameOf(inventory::ItemKind::Relic)) + ":"; // as traitsIn names them
        for (auto& trait : traits) {
            if (trait.id.starts_with(prefix)) trait.strength = reactor.strengthOf(std::string_view(trait.id).substr(prefix.size()), origins);
        }
        for (const auto& [power, strength] : powersOf(reactor.shapes(origins), powers)) {
            traits.push_back({"shape:" + power->id, power->trait, strength});
        }
        return traits;
    }
}
