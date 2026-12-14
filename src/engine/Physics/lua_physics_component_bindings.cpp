// the physics components' Lua helpers: see lua_physics_component_bindings.h
#include "engine/Physics/lua_physics_component_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <stdexcept>
#include <utility>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Physics/CollisionShape.h"
#include "engine/Physics/Hitbox.h"

namespace ms::engine::physics {
    void lua_collision_shape_helpers(sol::usertype<CollisionShape>& type) {
        type["vertices"] = [](const CollisionShape& value) { return sol::as_table(value.getVertices()); };
        type["vertex_count"] = [](const CollisionShape& value) { return value.getVertices().size(); };
        // shape:set_vertices({ sf.Vector2f, ... }): a new outline, around its entity's origin
        type["set_vertices"] = [](CollisionShape& value, const sol::table& vertices) {
            std::vector<sf::Vector2f> outline;
            for (const auto& pair : vertices) outline.push_back(pair.second.as<sf::Vector2f>());
            if (outline.size() < 3) throw std::runtime_error("set_vertices: an outline needs 3 points or more");
            value = CollisionShape(std::move(outline));
        };
        type["from_vertices"] = [](const sol::table& values) {
            std::vector<sf::Vector2f> vertices;
            for (const auto& pair : values) vertices.push_back(pair.second.as<sf::Vector2f>());
            return CollisionShape(std::move(vertices));
        };
    }

    void lua_hitbox_helpers(sol::usertype<Hitbox>& type) {
        type["rectangle_count"] = [](const Hitbox& value) { return value.rectangles.size(); };
        // a copy (a reference would point into the component); set_rectangle writes one
        type["get_rectangle"] = [](const Hitbox& value, const std::size_t index) -> OBB2D {
            if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
            return value.rectangles[index];
        };
        type["set_rectangle"] = [](Hitbox& value, const std::size_t index, const OBB2D& rectangle) {
            if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
            value.rectangles[index] = rectangle;
        };
        type["add_rectangle"] = [](Hitbox& value, const OBB2D& rectangle) { value.rectangles.push_back(rectangle); };
        type["clear"] = [](Hitbox& value) { value.rectangles.clear(); };
    }
}
