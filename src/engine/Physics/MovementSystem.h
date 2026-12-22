//
// Created by iformat on 10/13/26.
//

#ifndef METEORSHIP_MOVEMENTSYSTEM_H
#define METEORSHIP_MOVEMENTSYSTEM_H

#include <cmath>

#include "engine/Spatial/ChunkMember.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Pace.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"

namespace ms::engine::physics {
    class MovementSystem : public ecs::System {
    public:
        void update(float deltaTime) override {
            auto& ecs = getWorld().getECS();
            ecs.view<Rigidbody, ecs::Transform>(ecs::exclude<spatial::Dormant>)
                .each(
                    [&ecs, stepTime = deltaTime](ecs::Entity const& entity,
                                Rigidbody& rigidbody,
                                ecs::Transform& transform)
                    {
                        const float deltaTime = stepTime * ecs::paceOf(ecs, entity);
                        if (rigidbody.steering && rigidbody.maxAcceleration > 0.f) {
                            auto change = rigidbody.desiredVelocity - rigidbody.velocity;
                            const float maxChange = rigidbody.maxAcceleration * deltaTime;
                            if (change.lengthSquared() > maxChange * maxChange) {
                                change = change.normalized() * maxChange;
                            }
                            rigidbody.velocity += change;
                        } else if (rigidbody.steering) {
                            rigidbody.velocity = rigidbody.desiredVelocity;
                        }
                        rigidbody.velocity += rigidbody.acceleration * deltaTime;
                        if (rigidbody.drag > 0.f) {
                            rigidbody.velocity *= std::exp(-rigidbody.drag * deltaTime);
                        }
                        transform.move(rigidbody.velocity * deltaTime);
                        if (rigidbody.spin != 0.f) transform.rotate(sf::degrees(rigidbody.spin * deltaTime));
                    }
            );
        }
    };
}

#endif //METEORSHIP_MOVEMENTSYSTEM_H
