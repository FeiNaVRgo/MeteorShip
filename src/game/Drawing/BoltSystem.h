#ifndef METEORSHIP_BOLTSYSTEM_H
#define METEORSHIP_BOLTSYSTEM_H

#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/Drawable.h"
#include "game/Drawing/Bolt.h"

namespace ms::drawing {
    // Has each bolt (Bolt.h) take another way now and then, and removes it when its time is up. By
    // simulation time, so they stop while the game is paused; keeps going after game over.
    class BoltSystem : public engine::ecs::System {
        std::vector<engine::ecs::Entity> ended;

    public:
        [[nodiscard]] engine::ecs::SystemRole role() const override { return engine::ecs::SystemRole::Presentation; }

        void update(const float deltaTime) override {
            auto& ecs = getWorld().getECS();
            ended.clear();
            ecs.view<Bolt, engine::graphics::Drawable>().each(
                [this, deltaTime](const engine::ecs::Entity entity, Bolt& bolt, engine::graphics::Drawable& drawable) {
                    bolt.timeLeft -= deltaTime;
                    if (bolt.timeLeft <= 0.f) {
                        ended.push_back(entity);
                        return;
                    }
                    bolt.untilNewWay -= deltaTime;
                    if (bolt.untilNewWay > 0.f) return;
                    bolt.untilNewWay += Bolt::NewWayEvery;
                    drawable.vertices = boltShape(bolt.from, bolt.to, bolt.look, ++bolt.way);
                });
            for (const auto entity : ended) ecs.destroyEntity(entity); // after the view
        }

        void reset() override { ended.clear(); }
    };
}

#endif //METEORSHIP_BOLTSYSTEM_H
