#include "game/Systems/Drawing/GravityLensDrawing.h"

#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/RenderPipeline.h"
#include "engine/Utility/Math.h"
#include "game/Components/Gravity.h"
#include "game/Game.h"
#include "game/Systems/Drawing/Actions.h"

namespace ms::systems {
    void drawGravityLenses(engine::World& world) {
        auto& pipeline = world.getRenderPipeline();
        auto& assets = world.getGame().getAssetManager();
        const sf::View& camera = pipeline.camera();
        const sf::FloatRect view = engine::utility::visibleArea(camera);
        const sf::Vector2f viewSize = camera.getSize();
        world.getECS()
            .view<components::GravityLens, components::GravityWell, engine::components::Transform>(
                engine::ecs::exclude<engine::components::Dormant>)
            .each([&](const engine::ecs::Entity, const components::GravityLens& lens, const components::GravityWell& well,
                      const engine::components::Transform& transform) {
                if (lens.radius <= 0.f || lens.reach <= lens.radius || well.radius <= 0.f) return;
                const sf::Vector2f position = transform.getPosition();
                const float reach = well.radius * lens.reach;
                if (!engine::utility::centeredRect(position, {2.f * reach, 2.f * reach}).findIntersection(view)) return;
                const auto effect = makeShaderEffect(assets, lens.shader, 0.f);
                if (!effect.shader) return;

                // the scene under the square, and a quarter of it more around it: a lens
                // bends the light towards the hole, so it reads a little past its square
                // (the quasar's up to 1.04 times as far out)
                const sf::Vector2f perPixel = viewSize.componentWiseDiv(sf::Vector2f(pipeline.scene().getSize()));
                const sf::Vector2f half = sf::Vector2f{1.25f * reach, 1.25f * reach}.componentWiseDiv(perPixel);
                const sf::Vector2f middle = (position - view.position).componentWiseDiv(perPixel);
                const sf::Texture& behind = pipeline.snapshotScene({middle - half, 2.f * half});
                // texture coordinates -1..1 across the square, y down like the world
                sf::VertexArray square(sf::PrimitiveType::TriangleStrip, 4);
                const sf::Vector2f corners[4] = {{-1.f, -1.f}, {1.f, -1.f}, {-1.f, 1.f}, {1.f, 1.f}};
                for (std::size_t i = 0; i < 4; ++i) {
                    square[i] = sf::Vertex{position + corners[i] * reach, sf::Color::White, corners[i]};
                }
                // where the well is on screen as the shader samples it: 0..1 across, y
                // counted from the bottom (render textures are stored upside down)
                const sf::Vector2f relative = position - view.position;
                effect.apply(pipeline.time());
                effect.setIfUsed("scene", behind);
                effect.setIfUsed("center", sf::Vector2f(relative.x / viewSize.x, 1.f - relative.y / viewSize.y));
                effect.setIfUsed("extent", sf::Vector2f(reach / viewSize.x, reach / viewSize.y));
                effect.setIfUsed("einstein", lens.radius / lens.reach);
                effect.setIfUsed("horizon", 1.f / lens.reach);
                sf::RenderStates states;
                states.shader = effect.shader;
                states.blendMode = sf::BlendNone; // the bent stars replace the straight ones
                pipeline.scene().draw(square, states);
            });
    }
}
