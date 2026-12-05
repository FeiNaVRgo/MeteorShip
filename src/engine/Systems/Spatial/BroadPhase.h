#ifndef METEORSHIP_BROADPHASE_H
#define METEORSHIP_BROADPHASE_H

#include <algorithm>
#include <concepts>
#include <ranges>
#include <utility>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

#include "engine/ECS/Entity.h"

namespace ms::engine::systems {
    // anything that says which entity it is and where its bounds are
    template<typename T>
    concept HasEntityBounds = requires(const T& item) {
        { item.entity } -> std::convertible_to<ecs::Entity>;
        { item.bounds } -> std::convertible_to<sf::FloatRect>;
    };

    // a Quadtree or a SpatialIndex: appends the entities whose bounds overlap a rectangle
    template<typename T>
    concept RectQueryable = requires(const T& index, const sf::FloatRect& bounds, std::vector<ecs::Entity>& out) {
        index.queryInto(bounds, out);
    };

    using EntityPair = std::pair<ecs::Entity, ecs::Entity>;

    // Every pair of different entities whose bounds overlap in the index, where the first
    // comes from items and accept(other) says the other one counts. Each pair once,
    // smaller handle first, sorted. The vectors are the caller's, so a warm step
    // allocates nothing.
    template<RectQueryable Index, std::ranges::input_range Items, typename Accept>
        requires HasEntityBounds<std::ranges::range_value_t<Items>> && std::predicate<Accept&, ecs::Entity>
    void overlappingPairs(const Index& tree, Items&& items, Accept&& accept,
                          std::vector<ecs::Entity>& scratch, std::vector<EntityPair>& pairs) {
        pairs.clear();
        for (const auto& item : items) {
            scratch.clear();
            tree.queryInto(item.bounds, scratch);
            for (const auto candidate : scratch) {
                if (candidate != item.entity && accept(candidate)) pairs.push_back(ecs::orderedPair(item.entity, candidate));
            }
        }
        std::ranges::sort(pairs);
        pairs.erase(std::ranges::unique(pairs).begin(), pairs.end());
    }
}

#endif //METEORSHIP_BROADPHASE_H
