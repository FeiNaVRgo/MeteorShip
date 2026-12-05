#ifndef METEORSHIP_LIGHTINGSYSTEM_H
#define METEORSHIP_LIGHTINGSYSTEM_H

#include <cmath>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/Light.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/RenderPipeline.h"

namespace ms::engine::systems {
    // Ages timed lights (flashes) and hands every Light in view to the render pipeline.
    class LightingSystem : public ecs::System {
        // a smooth wobble in -1..1 that differs per light; not the game's RNG, so
        // flicker never changes a seeded run
        static float wobble(const float time, const ecs::Entity entity) {
            const float phase = static_cast<float>(entity % 997u) * 1.618f;
            return 0.6f * std::sin(time * 13.f + phase) + 0.4f * std::sin(time * 31.f + phase * 2.3f);
        }

    public:
        [[nodiscard]] ecs::SystemRole role() const override { return ecs::SystemRole::Presentation; }

        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            std::vector<ecs::Entity> ended;
            ecs.view<components::Light>(ecs::exclude<components::Dormant>).each([&](const ecs::Entity entity, components::Light& light) {
                if (light.duration <= 0.f) return; // permanent, or already ended
                light.age += deltaTime;
                if (light.age >= light.duration) ended.push_back(entity);
            });
            for (const auto entity : ended) {
                auto& light = ecs.getComponent<components::Light>(entity);
                if (light.removeEntity) {
                    // a negative duration marks it done, so it is queued only once
                    light.duration = -1.f;
                    world.queueRemoval(entity);
                } else {
                    ecs.removeComponent<components::Light>(entity);
                }
            }
        }

        void render() override {
            auto& world = getWorld();
            auto& pipeline = world.getRenderPipeline();
            if (!pipeline.settings.lighting) return;
            const auto& camera = pipeline.camera();
            const sf::FloatRect visible(camera.getCenter() - camera.getSize() / 2.f, camera.getSize());
            const float time = pipeline.time();
            world.getECS().view<components::Transform, components::Light>().each(
                [&](const ecs::Entity entity, const components::Transform& transform, const components::Light& light) {
                    if (light.duration < 0.f) return;
                    const sf::Vector2f position = transform.getTransform().transformPoint(light.offset);
                    const sf::FloatRect reach(position - sf::Vector2f(light.radius, light.radius),
                                              {light.radius * 2.f, light.radius * 2.f});
                    if (!visible.findIntersection(reach)) return;
                    float intensity = light.intensity;
                    if (light.duration > 0.f) {
                        const float left = 1.f - std::min(light.age / light.duration, 1.f);
                        switch (light.fade) {
                            case components::LightFade::Quadratic: intensity *= left * left; break;
                            case components::LightFade::Linear: intensity *= left; break;
                            case components::LightFade::None: break;
                        }
                    }
                    if (light.flicker > 0.f) intensity *= 1.f + 0.5f * light.flicker * wobble(time, entity);
                    pipeline.addLight(position, light.radius, light.color, intensity);
                });
        }
    };
}

#endif //METEORSHIP_LIGHTINGSYSTEM_H
