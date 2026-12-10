// SpriteBatch (engine/Graphics/SpriteBatch.h): pieces with the same key share a draw
// call, the order is kept, and sprites and shapes come out as the same triangles SFML
// would draw. Nothing here draws, so no OpenGL context is needed.

#include "TestFramework.h"

#include <array>
#include <cmath>

#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/Transform.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "engine/Graphics/SpriteBatch.h"

using namespace ms;
using engine::graphics::SpriteBatch;
using engine::graphics::SpriteKey;

namespace {
    bool near(const sf::Vector2f a, const sf::Vector2f b) {
        return std::abs(a.x - b.x) < 1e-4f && std::abs(a.y - b.y) < 1e-4f;
    }

    sf::VertexArray shape(const sf::PrimitiveType type, const std::size_t count) {
        sf::VertexArray result(type, count);
        for (std::size_t i = 0; i < count; ++i) result[i].position = {static_cast<float>(i), static_cast<float>(i * 10)};
        return result;
    }
}

TEST(sprite_batch_joins_pieces_with_the_same_key_and_keeps_the_order) {
    const sf::Texture first;
    const sf::Texture second;
    const sf::Sprite sprite(first, sf::IntRect({0, 0}, {4, 4}));
    SpriteBatch<> batch;
    batch.addSprite({&first}, sprite, sf::Transform::Identity, sf::Color::White);
    batch.addSprite({&first}, sprite, sf::Transform::Identity, sf::Color::White);
    CHECK(batch.pendingCalls() == 1);
    batch.addSprite({&second}, sprite, sf::Transform::Identity, sf::Color::White);
    // back to the first texture: a third call, so whatever came between stays under it
    batch.addSprite({&first}, sprite, sf::Transform::Identity, sf::Color::White);
    CHECK(batch.pendingCalls() == 3);
    // the same texture with another blend mode can't share a call either
    batch.addSprite({&first, sf::BlendAdd}, sprite, sf::Transform::Identity, sf::Color::White);
    CHECK(batch.pendingCalls() == 4);
    CHECK(batch.pendingVertices().size() == 5 * 6);
    batch.clear();
    CHECK(batch.empty() && batch.pendingVertices().empty());
}

TEST(sprite_batch_places_a_sprite_like_sfml_does) {
    const sf::Texture texture;
    sf::Sprite sprite(texture, sf::IntRect({8, 4}, {6, 2}));
    sprite.setOrigin({3.f, 1.f});
    sf::Transform entity;
    entity.translate({100.f, 50.f}).rotate(sf::degrees(30.f)).scale({2.f, -1.f});
    SpriteBatch<> batch;
    batch.addSprite({&texture}, sprite, entity, sf::Color::Red, 8.f);
    const auto vertices = batch.pendingVertices();
    CHECK(vertices.size() == 6);

    // the strip's corners: top left, bottom left, top right, bottom right
    const sf::Transform placed = entity * sprite.getTransform();
    const std::array<sf::Vector2f, 4> corners{sf::Vector2f{0.f, 0.f}, {0.f, 2.f}, {6.f, 0.f}, {6.f, 2.f}};
    // texture coordinates 8 times bigger: the sprite is read from its RotSprite copy
    const std::array<sf::Vector2f, 4> texture8{sf::Vector2f{64.f, 32.f}, {64.f, 48.f}, {112.f, 32.f}, {112.f, 48.f}};
    constexpr std::array<std::size_t, 6> order{0, 1, 2, 1, 2, 3};
    for (std::size_t i = 0; i < 6; ++i) {
        CHECK(near(vertices[i].position, placed.transformPoint(corners[order[i]])));
        CHECK(near(vertices[i].texCoords, texture8[order[i]]));
        CHECK(vertices[i].color == sf::Color::Red);
    }
}

TEST(sprite_batch_turns_fans_and_strips_into_triangles) {
    SpriteBatch<> batch;
    const sf::Transform moved = sf::Transform().translate({1000.f, 0.f});

    // a fan of 5: (0 1 2) (0 2 3) (0 3 4)
    const auto fan = batch.addShape({}, shape(sf::PrimitiveType::TriangleFan, 5), moved);
    CHECK(fan.size() == 9);
    constexpr std::array<std::size_t, 9> fanOrder{0, 1, 2, 0, 2, 3, 0, 3, 4};
    for (std::size_t i = 0; i < fan.size(); ++i) {
        const auto from = static_cast<float>(fanOrder[i]);
        CHECK(near(fan[i].position, {1000.f + from, from * 10.f}));
    }

    // a strip of 4: (0 1 2) (1 2 3)
    const auto strip = batch.addShape({}, shape(sf::PrimitiveType::TriangleStrip, 4), sf::Transform::Identity);
    CHECK(strip.size() == 6);
    constexpr std::array<std::size_t, 6> stripOrder{0, 1, 2, 1, 2, 3};
    for (std::size_t i = 0; i < strip.size(); ++i) {
        CHECK(near(strip[i].position, {static_cast<float>(stripOrder[i]), static_cast<float>(stripOrder[i] * 10)}));
    }

    // loose triangles keep whole ones only
    CHECK(batch.addShape({}, shape(sf::PrimitiveType::Triangles, 7), sf::Transform::Identity).size() == 6);
    // all untextured with the same blend mode: one draw call
    CHECK(batch.pendingCalls() == 1);
    CHECK(batch.pendingVertices().size() == 9 + 6 + 6);
}

TEST(sprite_batch_leaves_lines_and_points_to_the_caller) {
    CHECK(!SpriteBatch<>::joins(sf::PrimitiveType::Lines));
    CHECK(!SpriteBatch<>::joins(sf::PrimitiveType::Points));
    CHECK(SpriteBatch<>::joins(sf::PrimitiveType::TriangleFan));
    SpriteBatch<> batch;
    CHECK(batch.addShape({}, shape(sf::PrimitiveType::Lines, 4), sf::Transform::Identity).empty());
    CHECK(batch.addShape({}, shape(sf::PrimitiveType::TriangleFan, 2), sf::Transform::Identity).empty());
    CHECK(batch.empty());
}

TEST(sprite_batch_returns_added_vertices_to_recolour) {
    SpriteBatch<> batch;
    sf::VertexArray square = shape(sf::PrimitiveType::TriangleFan, 4);
    for (std::size_t i = 0; i < 4; ++i) square[i].color = sf::Color(200, 100, 50, 255);
    for (sf::Vertex& vertex : batch.addShape({}, square, sf::Transform::Identity)) vertex.color.a = 128;
    for (const sf::Vertex& vertex : batch.pendingVertices()) CHECK(vertex.color == sf::Color(200, 100, 50, 128));
    // the shape itself is untouched
    CHECK(square[0].color.a == 255);
}
