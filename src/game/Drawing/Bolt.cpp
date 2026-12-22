#include "game/Drawing/Bolt.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/Drawable.h"
#include "engine/Graphics/Light.h"

namespace ms::drawing {
    namespace {
        // -1 to 1, by those two numbers. Not the game's random numbers: what is only seen must not
        // change what happens (a run goes the same way for the same seed).
        float offset(const std::uint32_t way, const std::uint32_t point) {
            std::uint32_t bits = way * 2654435761u + point * 1597334677u;
            bits ^= bits >> 15;
            bits *= 2246822519u;
            bits ^= bits >> 13;
            return static_cast<float>(bits & 0xFFFFu) / 32767.5f - 1.f;
        }

        // the line through those points, that wide
        void appendLine(sf::VertexArray& triangles, const std::vector<sf::Vector2f>& points, const float width, const sf::Color color) {
            for (std::size_t i = 0; i + 1 < points.size(); ++i) {
                const auto along = points[i + 1] - points[i];
                if (along.lengthSquared() <= 0.f) continue;
                // each piece a little longer than it is, so that there are no gaps at the bends
                const auto reach = along.normalized() * (width * 0.25f);
                const auto side = along.perpendicular().normalized() * (width / 2.f);
                const auto from = points[i] - reach, to = points[i + 1] + reach;
                for (const auto corner : {from + side, to + side, to - side, from + side, to - side, from - side}) {
                    triangles.append(sf::Vertex{corner, color});
                }
            }
        }
    }

    sf::VertexArray boltShape(const sf::Vector2f from, const sf::Vector2f to, const BoltLook& look, const std::uint32_t way) {
        constexpr float PieceLength = 18.f; // px
        constexpr float Off = 11.f;         // px it strays from the straight line, at the most
        sf::VertexArray triangles(sf::PrimitiveType::Triangles);
        const auto along = to - from;
        const float length = along.length();
        if (!(length > 0.f)) return triangles;
        const auto pieces = static_cast<std::uint32_t>(std::clamp(length / PieceLength, 1.f, 64.f));
        const auto side = along.perpendicular() / length;
        const float most = std::min(Off, length * 0.12f);
        std::vector<sf::Vector2f> points;
        for (std::uint32_t i = 0; i <= pieces; ++i) {
            const float off = i == 0 || i == pieces ? 0.f : offset(way, i) * most;
            points.push_back(along * (static_cast<float>(i) / static_cast<float>(pieces) - 0.5f) + side * off);
        }
        auto glow = look.color;
        glow.a = static_cast<std::uint8_t>(glow.a / 2);
        appendLine(triangles, points, look.width, glow);
        appendLine(triangles, points, std::max(1.f, look.width / 3.f), sf::Color(255, 255, 240, look.color.a));
        return triangles;
    }

    engine::ecs::Entity spawnBolt(engine::World& world, const sf::Vector2f from, const sf::Vector2f to, const BoltLook& look) {
        if (from == to || look.duration <= 0.f || look.width <= 0.f) return engine::ecs::NullEntity;
        auto& ecs = world.getECS();
        static std::uint32_t bolts = 0;
        const Bolt bolt{.from = from, .to = to, .look = look, .timeLeft = look.duration, .way = ++bolts * 16u};
        const auto entity = ecs.createEntity();
        ecs.addComponent<engine::ecs::Transform>(entity).setPosition((from + to) / 2.f);
        engine::graphics::Drawable drawable;
        drawable.vertices = boltShape(from, to, look, bolt.way);
        drawable.glow = 1.5f;
        drawable.layer = 1; // over the ships it runs between
        ecs.addComponent<engine::graphics::Drawable>(entity, std::move(drawable));
        ecs.addComponent<Bolt>(entity, bolt);
        // where it hits
        const auto flash = ecs.createEntity();
        ecs.addComponent<engine::ecs::Transform>(flash).setPosition(to);
        ecs.addComponent<engine::graphics::Light>(flash, engine::graphics::Light{
            .color = look.color, .intensity = 1.2f, .radius = 90.f, .duration = look.duration, .removeEntity = true});
        return entity;
    }
}
