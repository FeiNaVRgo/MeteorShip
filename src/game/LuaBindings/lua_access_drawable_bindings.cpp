// lua_drawable_access_bind: see lua_component_access.h
#include "game/LuaBindings/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "engine/Components/Drawable.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "engine/LuaBindings/lua_component_refs.h"

namespace ms::scripting {
    void lua_drawable_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType) {
        // drawable:sprite() / drawable:vertices(): the live sprite and vertex array (nil
        // when it has none), found again on every use, so they are safe to keep (ECS6)
        engine::scripting::bind_part_ref<engine::graphics::AnimatedSprite>(lua, "sprite");
        engine::scripting::bind_part_ref<sf::VertexArray>(lua, "vertices");
        auto drawableRef = engine::scripting::bind_component_access<engine::components::Drawable>(lua, ecsType, "drawable");
        drawableRef["sprite"] = [](const engine::scripting::ComponentRef<engine::components::Drawable>& ref)
            -> std::optional<engine::scripting::PartRef<engine::graphics::AnimatedSprite>> {
            if (!ref.get().sprite) return std::nullopt;
            return engine::scripting::partOf<engine::graphics::AnimatedSprite>(
                ref, [](engine::components::Drawable& value) { return value.sprite ? &*value.sprite : nullptr; }, "drawable sprite");
        };
        drawableRef["vertices"] = [](const engine::scripting::ComponentRef<engine::components::Drawable>& ref) -> std::optional<engine::scripting::PartRef<sf::VertexArray>> {
            if (!ref.get().vertices) return std::nullopt;
            return engine::scripting::partOf<sf::VertexArray>(
                ref, [](engine::components::Drawable& value) { return value.vertices ? &*value.vertices : nullptr; }, "drawable vertices");
        };
    }
}
