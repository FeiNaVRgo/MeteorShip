// lua_drawable_access_bind: see lua_component_access.h
#include "LuaBindings/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "Components/Drawable.h"
#include "Graphics/AnimatedSprite.h"
#include "LuaBindings/lua_component_refs.h"

namespace ms::scripting {
    void lua_drawable_access_bind(sol::state& lua, sol::usertype<ecs::ECS>& ecsType) {
        using namespace components;
        // drawable:sprite() / drawable:vertices(): the live sprite and vertex array (nil
        // when it has none), found again on every use, so they are safe to keep (ECS6)
        bind_part_ref<graphics::AnimatedSprite>(lua, "sprite");
        bind_part_ref<sf::VertexArray>(lua, "vertices");
        auto drawableRef = bind_component_access<Drawable>(lua, ecsType, "drawable");
        drawableRef["sprite"] = [](const ComponentRef<Drawable>& ref)
            -> std::optional<PartRef<graphics::AnimatedSprite>> {
            if (!ref.get().sprite) return std::nullopt;
            return partOf<graphics::AnimatedSprite>(
                ref, [](Drawable& value) { return value.sprite ? &*value.sprite : nullptr; }, "drawable sprite");
        };
        drawableRef["vertices"] = [](const ComponentRef<Drawable>& ref) -> std::optional<PartRef<sf::VertexArray>> {
            if (!ref.get().vertices) return std::nullopt;
            return partOf<sf::VertexArray>(
                ref, [](Drawable& value) { return value.vertices ? &*value.vertices : nullptr; }, "drawable vertices");
        };
    }
}
