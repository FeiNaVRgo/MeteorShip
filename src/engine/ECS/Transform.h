//
// Created by iformat on 6/4/26.
//

#ifndef METEORSHIP_TRANSFORM_H
#define METEORSHIP_TRANSFORM_H

#include <SFML/Graphics/Transformable.hpp>
#include "engine/Saves/Serialization.h"
#include "engine/ECS/ComponentMark.h"

namespace ms::engine::ecs {
    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_transform_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.lua = &lua_transform_helpers, .save = true) Transform : public sf::Transformable {};
}

namespace ms::engine::saves {
    inline boost::json::value tag_invoke(to_json_tag, const ecs::Transform& t) {
        return boost::json::object{
            {"position", encode(t.getPosition())},
            {"rotation", t.getRotation().asDegrees()},
            {"scale",    encode(t.getScale())},
            {"origin",   encode(t.getOrigin())},
        };
    }

    inline ecs::Transform tag_invoke(from_json_tag, std::type_identity<ecs::Transform>,
                                        const boost::json::value& jv) {
        ecs::Transform t;
        t.setPosition(decode_field<sf::Vector2f>(jv, "position"));
        t.setRotation(sf::degrees(decode_field<float>(jv, "rotation")));
        t.setScale(decode_field<sf::Vector2f>(jv, "scale"));
        t.setOrigin(decode_field<sf::Vector2f>(jv, "origin"));
        return t;
    }
}

#endif //METEORSHIP_TRANSFORM_H
