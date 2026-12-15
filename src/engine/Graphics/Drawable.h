//
// Created by iformat on 6/19/26.
//

#ifndef METEORSHIP_DRAWABLE_H
#define METEORSHIP_DRAWABLE_H

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "engine/Graphics/AnimatedSprite.h"
#include "engine/ECS/ComponentMark.h"

namespace ms::engine::graphics {
    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_drawable_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.lua_type = "DrawableComponent", .lua = &lua_drawable_helpers) Drawable {
        MS_LUA_HIDDEN std::optional<sf::VertexArray> vertices;
        MS_LUA_HIDDEN std::optional<sf::Texture> texture;
        MS_LUA_HIDDEN std::optional<graphics::AnimatedSprite> sprite;
        // 0: drawn normally. Above 0: also drawn into the glow (emissive) buffer at this
        // brightness, so it blooms. 1 is the sprite's own brightness; up to 4 makes
        // small things (bullets) glow harder. Bullets, effects and pickups glow.
        float glow = 0.f;
        // The draw order: lower layers are drawn first, under the higher ones; 0 unless set.
        // MeteorShip puts a black hole's disk at -1, under the ships.
        int layer = 0;
        //think we should make a field with based on what we are drawing so we know what views to use
        //now we can make static functions for initialization of vertices
    };
}

#endif //METEORSHIP_DRAWABLE_H
