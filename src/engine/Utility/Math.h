#ifndef METEORSHIP_MATH_H
#define METEORSHIP_MATH_H

// Vector, angle and rectangle helpers that SFML doesn't have.
// Angles: "rotation" is SFML's sprite rotation (0 = nose up, clockwise);
// "angle" is the maths angle (0 = +x, towards +y).

#include <algorithm>
#include <cmath>
#include <concepts>
#include <limits>
#include <ranges>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Angle.hpp>
#include <SFML/System/Vector2.hpp>

namespace ms::engine::utility {
    // the unit vector a sprite with this rotation points along (its nose)
    inline sf::Vector2f angleToVector(const sf::Angle rotation) {
        return {std::sin(rotation.asRadians()), -std::cos(rotation.asRadians())};
    }

    inline sf::Vector2f directionFromAngle(const sf::Angle angle) {
        return {std::cos(angle.asRadians()), std::sin(angle.asRadians())};
    }

    inline sf::Angle angleFromDirection(const sf::Vector2f direction) {
        return sf::radians(std::atan2(direction.y, direction.x));
    }

    // the sprite rotation that points the nose along direction
    inline sf::Angle rotationFromDirection(const sf::Vector2f direction) {
        return sf::radians(std::atan2(direction.x, -direction.y));
    }

    inline float squaredDistance(const sf::Vector2f first, const sf::Vector2f second) {
        return (second - first).lengthSquared();
    }

    [[nodiscard]] inline bool isFinite(const sf::Vector2f vector) {
        return std::isfinite(vector.x) && std::isfinite(vector.y);
    }

    inline sf::FloatRect centeredRect(const sf::Vector2f center, const sf::Vector2f size) {
        return {center - size / 2.f, size};
    }

    // a.findIntersection(b).has_value() for rectangles whose sizes aren't negative, without
    // making the intersection: for the loops that test many pairs (collision, the quadtree)
    [[nodiscard]] constexpr bool overlaps(const sf::FloatRect& a, const sf::FloatRect& b) {
        const float left = a.position.x > b.position.x ? a.position.x : b.position.x;
        const float top = a.position.y > b.position.y ? a.position.y : b.position.y;
        const float aRight = a.position.x + a.size.x;
        const float bRight = b.position.x + b.size.x;
        const float aBottom = a.position.y + a.size.y;
        const float bBottom = b.position.y + b.size.y;
        return left < (aRight < bRight ? aRight : bRight) && top < (aBottom < bBottom ? aBottom : bBottom);
    }

    // the smallest rectangle around every point; empty at the origin for no points
    template<std::ranges::input_range Points>
        requires std::convertible_to<std::ranges::range_value_t<Points>, sf::Vector2f>
    [[nodiscard]] sf::FloatRect boundsOf(const Points& points) {
        if (std::ranges::empty(points)) return {};
        sf::Vector2f minimum{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
        sf::Vector2f maximum{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
        for (const sf::Vector2f point : points) {
            minimum = {std::min(minimum.x, point.x), std::min(minimum.y, point.y)};
            maximum = {std::max(maximum.x, point.x), std::max(maximum.y, point.y)};
        }
        return {minimum, maximum - minimum};
    }

    // what the view shows, in world coordinates
    [[nodiscard]] inline sf::FloatRect visibleArea(const sf::View& view) {
        return centeredRect(view.getCenter(), view.getSize());
    }

    // a view with one world unit per window pixel and the origin in the top-left corner
    [[nodiscard]] inline sf::View pixelView(const sf::Vector2f windowSize) {
        return sf::View(sf::FloatRect({0.f, 0.f}, windowSize));
    }

    // How far to go along direction from the centre of a rectangle with these half
    // sizes before reaching its edge (in units of direction's length).
    [[nodiscard]] inline float distanceToRectEdge(const sf::Vector2f direction, const sf::Vector2f halfSize) {
        constexpr float infinity = std::numeric_limits<float>::infinity();
        const float tx = direction.x != 0.f ? halfSize.x / std::abs(direction.x) : infinity;
        const float ty = direction.y != 0.f ? halfSize.y / std::abs(direction.y) : infinity;
        return std::min(tx, ty);
    }

    // counts a timer towards 0 without passing it; returns true while it is still running
    template<std::floating_point T>
    bool countDown(T& timer, const T deltaTime) {
        timer = std::max(T{}, timer - deltaTime);
        return timer > T{};
    }

    // a value that follows its samples smoothly; each sample moves it `rate` of the way
    template<typename T, auto Rate = 0.05f>
    struct RunningAverage {
        T value{};

        void add(const T& sample) { value += (sample - value) * Rate; }
        [[nodiscard]] const T& get() const { return value; }
    };
}

#endif //METEORSHIP_MATH_H
