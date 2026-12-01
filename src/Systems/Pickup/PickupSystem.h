#ifndef METEORSHIP_PICKUPSYSTEM_H
#define METEORSHIP_PICKUPSYSTEM_H

#include <cmath>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "Components/Drawable.h"
#include "Components/Pickup.h"
#include "Components/Transform.h"
#include "ECS/System.h"
#include "ECS/World.h"
#include "Systems/Queries.h"

namespace ms::systems {
    // Things lying in space: they spin, blink before they vanish, and magnetic ones
    // (scrap) drift towards a ship close by. Touching one collects it: a script's pickup
    // runs its on_collect, anything else goes to the collector (the scene). Either says
    // whether it was taken (a full inventory leaves a spell where it is).
    class PickupSystem : public ecs::System {
    public:
        using Tuning = components::PickupTuning;
        using Collector = std::function<bool(const components::Pickup&)>;

    private:
        Collector collect;
        Tuning tuning;
        std::vector<ecs::Entity> touched;

        static void setAlpha(components::Drawable& drawable, const std::uint8_t alpha) {
            if (drawable.sprite) drawable.sprite->sprite.setColor(sf::Color(255, 255, 255, alpha));
            if (drawable.vertices) {
                for (std::size_t i = 0; i < drawable.vertices->getVertexCount(); ++i) (*drawable.vertices)[i].color.a = alpha;
            }
        }

        void take(const ecs::Entity entity, components::Pickup& pickup) {
            pickup.taken = true;
            getWorld().queueRemoval(entity);
        }

    public:
        explicit PickupSystem(Collector collect) : collect(std::move(collect)) {}
        PickupSystem(Collector collect, const Tuning& tuning) : collect(std::move(collect)), tuning(tuning) {}

        // the ship's "pickups" settings, set for each run
        void setTuning(const Tuning& newTuning) { tuning = newTuning; }

        void update(const float deltaTime) override {
            auto& ecs = getWorld().getECS();
            const auto player = livingPlayer(ecs);
            const auto shipPosition = player ? positionOf(ecs, *player) : std::nullopt;

            touched.clear();
            ecs.view<components::Pickup, components::Transform>().each(
                [&](const ecs::Entity entity, components::Pickup& pickup, components::Transform& transform) {
                    if (pickup.taken) return;
                    pickup.lifeLeft -= deltaTime;
                    transform.rotate(sf::degrees(tuning.spinSpeed * deltaTime));
                    if (auto* drawable = ecs.tryGetComponent<components::Drawable>(entity)) {
                        const bool dim = pickup.lifeLeft < tuning.blinkTime &&
                                         static_cast<int>(pickup.lifeLeft * 6.f) % 2 == 1;
                        setAlpha(*drawable, dim ? 70 : 255);
                    }
                    if (pickup.lifeLeft <= 0.f) {
                        take(entity, pickup);
                        return;
                    }
                    if (!shipPosition) return;
                    const sf::Vector2f toShip = *shipPosition - transform.getPosition();
                    const float distanceSquared = toShip.lengthSquared();
                    if (distanceSquared <= tuning.pickupRadius * tuning.pickupRadius) {
                        touched.push_back(entity);
                    } else if (pickup.magnetic && distanceSquared <= tuning.magnetRadius * tuning.magnetRadius) {
                        const float distance = std::sqrt(distanceSquared);
                        transform.move(toShip / distance * std::min(distance, tuning.magnetSpeed * deltaTime));
                    }
                });

            // collected after the view, because collecting may add entities (sounds, effects)
            for (const auto entity : touched) {
                const auto* pickup = ecs.tryGetComponent<components::Pickup>(entity);
                if (!pickup || pickup->taken) continue;
                const components::Pickup item = *pickup; // the collector may move the pools
                if (!(item.onCollect ? collectScripted(entity, item, *player) : collect(item))) continue;
                if (auto* stillThere = ecs.tryGetComponent<components::Pickup>(entity)) take(entity, *stillThere);
            }
        }

        void reset() override { touched.clear(); }

    private:
        // a script's pickup: its on_collect says whether it was taken
        bool collectScripted(const ecs::Entity entity, const components::Pickup& item, const ecs::Entity ship) {
            auto& world = getWorld();
            components::PickupContext context{.world = world, .pickup = entity, .ship = ship,
                                              .position = positionOf(world.getECS(), entity).value_or(sf::Vector2f{})};
            return item.onCollect(context);
        }
    };
}

#endif //METEORSHIP_PICKUPSYSTEM_H
