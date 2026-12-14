// the Drawable's Lua helper (named in its mark, Drawable.h)
#include "engine/Scripting/sol_optional_compat.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include <sol/sol.hpp>

#include "engine/Files/DataPath.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "engine/Graphics/Drawable.h"
#include "engine/Scripting/LuaComponent.h"
#include "engine/Scripting/lua_component_refs.h"

namespace ms::engine::graphics {
    // has_vertices/texture/sprite, vertices(), set_vertices, set_texture_from_file,
    // set_sprite, sprite(); on ecs:get_drawable(e) sprite() and vertices() are parts that
    // are found again on every use, so they are safe to keep (ECS6)
    void lua_drawable_helpers(scripting::LuaComponent& type) {
        type.method("has_vertices", [](const Drawable& value) { return value.vertices.has_value(); });
        type.method("has_texture", [](const Drawable& value) { return value.texture.has_value(); });
        type.method("has_sprite", [](const Drawable& value) { return value.sprite.has_value(); });
        type.method("vertices", [](Drawable& value) -> sf::VertexArray* { return value.vertices ? &*value.vertices : nullptr; });
        type.method("set_vertices", [](Drawable& value, const sf::VertexArray& vertices) { value.vertices = vertices; });
        type.method("set_texture_from_file", [](Drawable& value, const std::string& path) {
            sf::Texture texture;
            if (!texture.loadFromFile(files::modDataPath(path))) throw std::runtime_error("failed to load texture: " + path);
            value.texture.emplace(std::move(texture));
        });
        type.method("set_sprite", [](Drawable& value, const sf::Texture& texture, const sf::IntRect& rect, const int frameCount) {
            value.sprite.emplace(texture, rect, frameCount, std::nullopt);
        });
        type.method("sprite", [](Drawable& value) -> AnimatedSprite* { return value.sprite ? &*value.sprite : nullptr; });

        scripting::bind_part_ref<AnimatedSprite>(type.lua(), "sprite");
        scripting::bind_part_ref<sf::VertexArray>(type.lua(), "vertices");
        type.reference_method("sprite", [](const scripting::ComponentRef<Drawable>& ref)
            -> std::optional<scripting::PartRef<AnimatedSprite>> {
            if (!ref.get().sprite) return std::nullopt;
            return scripting::partOf<AnimatedSprite>(
                ref, [](Drawable& value) { return value.sprite ? &*value.sprite : nullptr; }, "drawable sprite");
        });
        type.reference_method("vertices", [](const scripting::ComponentRef<Drawable>& ref)
            -> std::optional<scripting::PartRef<sf::VertexArray>> {
            if (!ref.get().vertices) return std::nullopt;
            return scripting::partOf<sf::VertexArray>(
                ref, [](Drawable& value) { return value.vertices ? &*value.vertices : nullptr; }, "drawable vertices");
        });
    }
}
