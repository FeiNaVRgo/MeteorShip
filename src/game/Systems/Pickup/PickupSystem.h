#ifndef METEORSHIP_PICKUPSYSTEM_H
#define METEORSHIP_PICKUPSYSTEM_H

#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/Drawable.h"
#include "game/Components/Pickup.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Queries.h"

namespace ms::systems {
    // Things lying in space: they spin, blink before they vanish ("pickup_expiring" in
    // actions.json), thrown ones glide to a stop, and magnetic ones (scrap) drift towards
    // a ship close by. Touching one collects it, except items and other `interact`
    // pickups: the nearest of those within reach is the interactable one, collected on
    // requestInteract (E). A script's pickup runs its on_collect, anything else goes to
    // the collector (the scene). Either says whether it was taken (a full inventory
    // leaves a spell where it is).
    class PickupSystem : public engine::ecs::System {
    public:
        using Tuning = components::PickupTuning;
        using Collector = std::function<bool(const components::Pickup&)>;

    private:
        Collector collect;
        Tuning tuning;
        std::vector<engine::ecs::Entity> touched;
        std::vector<engine::ecs::Entity> expiring;
        // the interact pickup closest to the ship and within reach, as of the last step
        std::optional<engine::ecs::Entity> interactable;
        bool interactRequested = false;

        void take(const engine::ecs::Entity entity, components::Pickup& pickup) {
            pickup.taken = true;
            getWorld().queueRemoval(entity);
        }

    public:
        explicit PickupSystem(Collector collect) : collect(std::move(collect)) {}
        PickupSystem(Collector collect, const Tuning& tuning) : collect(std::move(collect)), tuning(tuning) {}

        // the ship's "pickups" settings, set for each run
        void setTuning(const Tuning& newTuning) { tuning = newTuning; }
        [[nodiscard]] const Tuning& getTuning() const { return tuning; }

        // the item (or other interact pickup) E would collect now; check it is still alive
        [[nodiscard]] std::optional<engine::ecs::Entity> getInteractable() const { return interactable; }
        // collect the interactable pickup on the next step
        void requestInteract() { interactRequested = true; }

        void update(const float deltaTime) override {
            auto& ecs = getWorld().getECS();
            const auto player = livingPlayer(ecs);
            const auto shipPosition = player ? positionOf(ecs, *player) : std::nullopt;

            touched.clear();
            expiring.clear();
            interactable.reset();
            float interactableDistance = tuning.interactRadius * tuning.interactRadius;
            // the glide loses this much of its speed this step
            const float glide = std::exp(-tuning.glideDrag * deltaTime);
            ecs.view<components::Pickup, engine::components::Transform>(engine::ecs::exclude<engine::components::Dormant>).each(
                [&](const engine::ecs::Entity entity, components::Pickup& pickup, engine::components::Transform& transform) {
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
                if (ecs.isEntityAlive(entity)) triggerAction(getWorld(), "pickup_expiring", entity);
            }

            // E was pressed: the interactable pickup is collected like a touched one
            if (std::exchange(interactRequested, false) && interactable) touched.push_back(*interactable);

            // collected after the view, because collecting may add entities (sounds, effects)
            for (const auto entity : touched) {
                const auto* pickup = ecs.tryGetComponent<components::Pickup>(entity);
                if (!pickup || pickup->taken) continue;
                const components::Pickup item = *pickup; // the collector may move the pools
                if (!(item.onCollect ? collectScripted(entity, item, *player) : collect(item))) continue;
                if (auto* stillThere = ecs.tryGetComponent<components::Pickup>(entity)) take(entity, *stillThere);
                if (interactable == entity) interactable.reset();
            }
        }

        void reset() override {
            touched.clear();
            expiring.clear();
            interactable.reset();
            interactRequested = false;
        }

    private:
        // a script's pickup: its on_collect says whether it was taken
        bool collectScripted(const engine::ecs::Entity entity, const components::Pickup& item, const engine::ecs::Entity ship) {
            auto& world = getWorld();
            components::PickupContext context{.world = world, .pickup = entity, .ship = ship,
                                              .position = positionOf(world.getECS(), entity).value_or(sf::Vector2f{})};
            return item.onCollect(context);
        }
    };
}

#endif //METEORSHIP_PICKUPSYSTEM_H
