// the physics components' Lua helpers (named in their marks: CollisionShape.h, Hitbox.h)
#include "engine/Scripting/sol_optional_compat.h"

#include <stdexcept>
#include <utility>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Physics/CollisionShape.h"
#include "engine/Physics/Hitbox.h"
#include "engine/Scripting/LuaComponent.h"

namespace ms::engine::physics {
    namespace {
        std::vector<sf::Vector2f> outlineOf(const sol::table& vertices) {
            std::vector<sf::Vector2f> outline;
            for (const auto& pair : vertices) outline.push_back(pair.second.as<sf::Vector2f>());
            return outline;
        }
    }

    // shape:vertices(), vertex_count(), set_vertices({...}); CollisionShape.from_vertices({...})
    void lua_collision_shape_helpers(scripting::LuaComponent& type) {
        type.method("vertices", [](const CollisionShape& value) { return sol::as_table(value.getVertices()); });
        type.method("vertex_count", [](const CollisionShape& value) { return value.getVertices().size(); });
        // shape:set_vertices({ sf.Vector2f, ... }): a new outline, around its entity's origin
        type.method("set_vertices", [](CollisionShape& value, const sol::table& vertices) {
            auto outline = outlineOf(vertices);
            if (outline.size() < 3) throw std::runtime_error("set_vertices: an outline needs 3 points or more");
            value = CollisionShape(std::move(outline));
        });
        type.function("from_vertices", [](const sol::table& vertices) { return CollisionShape(outlineOf(vertices)); });
    }

    // hitbox:rectangle_count(), get_rectangle(i), set_rectangle(i, r), add_rectangle(r), clear()
    void lua_hitbox_helpers(scripting::LuaComponent& type) {
        type.method("rectangle_count", [](const Hitbox& value) { return value.rectangles.size(); });
        // a copy (a reference would point into the component); set_rectangle writes one
        type.method("get_rectangle", [](const Hitbox& value, const std::size_t index) -> OBB2D {
            if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
            return value.rectangles[index];
        });
        type.method("set_rectangle", [](Hitbox& value, const std::size_t index, const OBB2D& rectangle) {
            if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
            value.rectangles[index] = rectangle;
        });
        type.method("add_rectangle", [](Hitbox& value, const OBB2D& rectangle) { value.rectangles.push_back(rectangle); });
        type.method("clear", [](Hitbox& value) { value.rectangles.clear(); });
    }
}
