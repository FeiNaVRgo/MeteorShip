#ifndef METEORSHIP_PICKUPSYSTEM_H
#define METEORSHIP_PICKUPSYSTEM_H

#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "engine/Spatial/ChunkMember.h"
#include "engine/Graphics/Drawable.h"
#include "game/Inventory/Pickup.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "game/Drawing/Actions.h"
#include "game/Combat/Queries.h"

namespace ms::inventory {
    // Things lying in space: they spin, blink before they vanish ("pickup_expiring" in
    // actions.json), thrown ones glide to a stop, and magnetic ones (scrap) drift towards
    // a ship close by. Touching one collects it, except items and other `interact`
    // pickups: the nearest of those within reach goes in the ship's PickupReach::inReach
    // and is collected once its interactRequested is set (E). A script's pickup runs its
    // on_collect, anything else goes to the collector (the scene). Either says whether it
    // was taken (a full inventory leaves a spell where it is). How far all this reaches
    // is the ship's PickupReach::tuning; the defaults while there is no ship.
    class PickupSystem : public engine::ecs::System {
    public:
        using Tuning = PickupTuning;
        using Collector = std::function<bool(const Pickup&)>;

    private:
        Collector collect;
        std::vector<engine::ecs::Entity> touched;
        std::vector<engine::ecs::Entity> expiring;

        void take(const engine::ecs::Entity entity, Pickup& pickup) {
            pickup.taken = true;
            getWorld().queueRemoval(entity);
        }

    public:
        explicit PickupSystem(Collector collect) : collect(std::move(collect)) {}

        void update(const float deltaTime) override {
            auto& ecs = getWorld().getECS();
            const auto player = combat::livingPlayer(ecs);
            const auto shipPosition = player ? combat::positionOf(ecs, *player) : std::nullopt;
            // the ship's reach, read now (collecting may move the pools) and written back at the end
            const auto reacher = ecs.first<PickupReach>();
            auto* reach = ecs.tryGetComponent<PickupReach>(reacher);
            const Tuning tuning = reach ? reach->tuning : Tuning{};
            const bool interactRequested = reach && std::exchange(reach->interactRequested, false);

            touched.clear();
            expiring.clear();
            // the interact pickup closest to the ship and within reach
            std::optional<engine::ecs::Entity> interactable;
            float interactableDistance = tuning.interactRadius * tuning.interactRadius;
            // the glide loses this much of its speed this step
            const float glide = std::exp(-tuning.glideDrag * deltaTime);
            ecs.view<Pickup, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [&](const engine::ecs::Entity entity, Pickup& pickup, engine::ecs::Transform& transform) {
                    if (pickup.taken) return;
                    // about to vanish: "pickup_expiring" (actions.json makes it blink)
                    if (pickup.lifeLeft > tuning.blinkTime && pickup.lifeLeft - deltaTime <= tuning.blinkTime) {
                        expiring.push_back(entity);
                    }
                    pickup.lifeLeft -= deltaTime;
                    transform.rotate(sf::degrees(tuning.spinSpeed * deltaTime));
                    if (pickup.velocity != sf::Vector2f{}) {
                        transform.move(pickup.velocity * deltaTime);
                        pickup.velocity *= glide;
                        if (pickup.velocity.lengthSquared() < 1.f) pickup.velocity = {};
                    }
                    if (pickup.lifeLeft <= 0.f) {
                        take(entity, pickup);
                        return;
                    }
                    if (!shipPosition) return;
                    const sf::Vector2f toShip = *shipPosition - transform.getPosition();
                    const float distanceSquared = toShip.lengthSquared();
                    if (pickup.interact) {
                        // waits for E; the closest one in reach is the one E takes
                        if (distanceSquared <= interactableDistance) {
                            interactableDistance = distanceSquared;
                            interactable = entity;
                        }
                        return;
                    }
                    if (distanceSquared <= tuning.pickupRadius * tuning.pickupRadius) {
                        touched.push_back(entity);
                    } else if (pickup.magnetic && distanceSquared <= tuning.magnetRadius * tuning.magnetRadius) {
                        const float distance = std::sqrt(distanceSquared);
                        transform.move(toShip / distance * std::min(distance, tuning.magnetSpeed * deltaTime));
                    }
                });

            // after the view, because effects add entities
            for (const auto entity : expiring) {
                if (ecs.isEntityAlive(entity)) drawing::triggerAction(getWorld(), "pickup_expiring", entity);
            }

            // E was pressed: the interactable pickup is collected like a touched one
            if (interactRequested && interactable) touched.push_back(*interactable);

            // collected after the view, because collecting may add entities (sounds, effects)
            for (const auto entity : touched) {
                const auto* pickup = ecs.tryGetComponent<Pickup>(entity);
                if (!pickup || pickup->taken) continue;
                const Pickup item = *pickup; // the collector may move the pools
                if (!(item.onCollect ? collectScripted(entity, item, *player) : collect(item))) continue;
                if (auto* stillThere = ecs.tryGetComponent<Pickup>(entity)) take(entity, *stillThere);
                if (interactable == entity) interactable.reset();
            }
            if (auto* stillReaching = ecs.tryGetComponent<PickupReach>(reacher)) {
                stillReaching->inReach = interactable;
            }
        }

        void reset() override {
            touched.clear();
            expiring.clear();
        }

    private:
        // a script's pickup: its on_collect says whether it was taken
        bool collectScripted(const engine::ecs::Entity entity, const Pickup& item, const engine::ecs::Entity ship) {
            auto& world = getWorld();
            PickupContext context{.world = world, .pickup = entity, .ship = ship,
                                              .position = combat::positionOf(world.getECS(), entity).value_or(sf::Vector2f{})};
            return item.onCollect(context);
        }
    };
}

#endif //METEORSHIP_PICKUPSYSTEM_H
