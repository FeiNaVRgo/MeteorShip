//
// Created by iformat on 10/13/26.
//

#ifndef METEORSHIP_MOVEMENTSYSTEM_H
#define METEORSHIP_MOVEMENTSYSTEM_H

#include <cmath>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"

namespace ms::engine::systems {
    class MovementSystem : public ecs::System {
    public:
        void update(float deltaTime) override {
            getWorld().getECS().view<components::Rigidbody, components::Transform>(ecs::exclude<components::Dormant>)
                .each(
                    [deltaTime](ecs::Entity const&,
                                components::Rigidbody& rigidbody,
                                components::Transform& transform)
                    {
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
