#include "game/Run/MapSurvey.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "engine/ECS/Body.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/Drawable.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/Spatial/ChunkMember.h"
#include "game/Combat/Health.h"
#include "game/Inventory/Pickup.h"
#include "game/Run/StarMap.h"
#include "game/World/Gravity.h"

namespace ms::run {
    namespace {
        // px/s; a field's rocks drift slower than this, those circling a black hole go faster
        constexpr float DriftSpeed = 20.f;

        // how far a body reaches from its middle: a well by its own size (its picture is much
        // wider), anything else as big as it is drawn
        float radiusOf(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const engine::ecs::Body& body,
                       const engine::ecs::Transform& transform) {
            if (const auto* well = ecs.tryGetComponent<world::GravityWell>(entity)) return well->radius;
            if (const auto* drawable = ecs.tryGetComponent<engine::graphics::Drawable>(entity); drawable && drawable->vertices) {
                const auto size = drawable->vertices->getBounds().size;
                return std::max(size.x, size.y) / 2.f * std::abs(transform.getScale().x);
            }
            constexpr float Usual = 32.f;
            return Usual * body.scale;
        }

        // the structures in sight that aren't on the map yet
        void discover(engine::World& world, StarMap& map, const sf::FloatRect& sight, std::vector<std::string>& found) {
            const auto& sectors = world.getSectors();
            const auto chunks = sectors.getGrid().rangeOf(sight);
            const engine::spatial::ChunkRange around{sectors.sectorOf(chunks.min), sectors.sectorOf(chunks.max)};
            around.forEach([&](const engine::spatial::SectorCoord coord) {
                const auto* sector = sectors.find(coord);
                if (!sector) return;
                for (const auto& structure : sector->structures) {
                    const bool seen = std::ranges::any_of(structure.pieces, [&](const engine::spatial::StructurePiece& piece) {
                        return sight.contains(piece.recipe.position);
                    });
                    if (seen && map.discover({.id = structure.id, .at = structure.center, .min = structure.footprint.min, .max = structure.footprint.max})) {
                        found.push_back(structure.id);
                    }
                }
            });
        }
    }

    std::vector<std::string> survey(engine::World& world, StarMap& map, const sf::FloatRect& sight) {
        auto& ecs = world.getECS();
        const auto& grid = world.getChunks().getGrid();
        std::vector<MapMark> lying;
        std::vector<MapMark> moving;
        ecs.view<engine::ecs::Body, engine::ecs::Transform>().each(
            [&](const engine::ecs::Entity entity, const engine::ecs::Body& body, const engine::ecs::Transform& transform) {
                const auto position = transform.getPosition();
                if (!sight.contains(position)) return;
                if (const auto* health = ecs.tryGetComponent<combat::Health>(entity); health && health->dead) return;
                const auto* well = ecs.tryGetComponent<world::GravityWell>(entity);
                const auto* rigidbody = ecs.tryGetComponent<engine::physics::Rigidbody>(entity);
                const bool drifts = !rigidbody || rigidbody->velocity.lengthSquared() <= DriftSpeed * DriftSpeed;
                const bool stays = drifts && ecs.hasComponent<engine::spatial::ChunkMember>(entity);
                (stays ? lying : moving).push_back({.kind = body.kind,
                                                    .at = position,
                                                    .radius = radiusOf(ecs, entity, body, transform),
                                                    .pull = well ? well->reach : 0.f});
            });
        ecs.view<inventory::Pickup, engine::ecs::Transform>().each(
            [&](const engine::ecs::Entity, const inventory::Pickup& pickup, const engine::ecs::Transform& transform) {
                const auto position = transform.getPosition();
                if (pickup.taken || !sight.contains(position)) return;
                const bool stays = pickup.lifeLeft == inventory::Pickup::Forever;
                (stays ? lying : moving).push_back({.kind = pickup.scrap > 0 ? "scrap" : "item", .at = position});
            });
        map.reveal(grid, sight);
        map.remember(grid, sight, std::move(lying), std::move(moving));
        std::vector<std::string> found;
        discover(world, map, sight, found);
        return found;
    }
}
