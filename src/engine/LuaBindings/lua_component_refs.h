#ifndef METEORSHIP_LUA_COMPONENT_REFS_H
#define METEORSHIP_LUA_COMPONENT_REFS_H

// What Lua gets for a component (ecs:get_<name>, ecs:add_<name>) and for the parts of
// one it may keep (a Drawable's sprite): references that hold how to find the thing, not
// a pointer to it, so a script can never touch memory that moved or was freed. Kept out
// of lua_game_bindings.h so the tests can bind components of their own.

#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Vertex.hpp>
#include <SFML/System/Angle.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>
#include <sol/sol.hpp>

#include "engine/ECS/ECS.h"
// std::optional is a range in C++26; this keeps sol from treating it as a container
#include "engine/LuaBindings/sol_optional_compat.h"

namespace ms::engine::scripting {
    // What Lua gets from ecs:get_<name>(entity). It holds the entity, not a pointer:
    // every field access looks the component up again. If the entity or component is
    // gone, the access raises a Lua error (logged by the caller, see Scripting/LuaCall.h).
    template<typename T>
    struct ComponentRef {
        ecs::ECS* ecs = nullptr;
        ecs::Entity entity = ecs::NullEntity;

        [[nodiscard]] bool valid() const {
            return ecs != nullptr && ecs->isEntityAlive(entity) && ecs->hasComponent<T>(entity);
        }

        T& get() const {
            if (!valid()) {
                throw std::runtime_error("stale component reference: entity " + std::to_string(entity) +
                                         " no longer has this component");
            }
            return ecs->getComponent<T>(entity);
        }
    };

    // A part of a component that Lua may keep (a Drawable's sprite, its vertices). Like
    // ComponentRef it is found again on every access; `find` gives nullptr once the
    // entity, the component or the part is gone, and using it then raises a Lua error.
    template<typename Part>
    struct PartRef {
        std::function<Part*()> find;
        std::string what; // for the error: "drawable sprite"

        [[nodiscard]] bool valid() const { return find && find() != nullptr; }

        Part& get() const {
            Part* part = find ? find() : nullptr;
            if (!part) throw std::runtime_error("stale " + what + " reference: it is gone");
            return *part;
        }
    };

    // the part of a component that `pick` finds (nullptr: there is none), as a PartRef:
    //   partOf<AnimatedSprite>(drawableRef, [](Drawable& d) { return d.sprite ? &*d.sprite : nullptr; }, "sprite")
    template<typename Part, typename T, typename Pick>
    PartRef<Part> partOf(const ComponentRef<T>& owner, Pick pick, std::string what) {
        return {[owner, pick]() -> Part* { return owner.valid() ? pick(owner.get()) : nullptr; }, std::move(what)};
    }

    namespace detail {
        // Value types reached through a reference are handed to Lua as copies, so a script
        // can't keep a pointer into a component (ECS audit, ECS6). Writing ref.velocity = v
        // still works (it goes through __newindex), but ref.velocity.x = 5 changes only
        // the copy. Method results are copied the same way.
        inline sol::object copyIfValueType(sol::state_view lua, const sol::object& value) {
            if (value.get_type() != sol::type::userdata) return value;
            if (value.is<sf::Vector2f>()) return sol::make_object(lua, value.as<sf::Vector2f>());
            if (value.is<sf::Vector2i>()) return sol::make_object(lua, value.as<sf::Vector2i>());
            if (value.is<sf::Vector2u>()) return sol::make_object(lua, value.as<sf::Vector2u>());
            if (value.is<sf::Vector3f>()) return sol::make_object(lua, value.as<sf::Vector3f>());
            if (value.is<sf::FloatRect>()) return sol::make_object(lua, value.as<sf::FloatRect>());
            if (value.is<sf::IntRect>()) return sol::make_object(lua, value.as<sf::IntRect>());
            if (value.is<sf::Angle>()) return sol::make_object(lua, value.as<sf::Angle>());
            if (value.is<sf::Color>()) return sol::make_object(lua, value.as<sf::Color>());
            if (value.is<sf::Vertex>()) return sol::make_object(lua, value.as<sf::Vertex>());
            if (value.is<sf::Sprite>()) return sol::make_object(lua, value.as<sf::Sprite>());
            return value;
        }

        // __index and __newindex for a reference (ComponentRef, PartRef): each access finds
        // the target again through ref.get(), reads or writes it, and copies value types.
        template<typename Ref>
        void bind_live_access(sol::usertype<Ref>& refType) {
            refType[sol::meta_function::index] =
                [](const Ref& ref, sol::object key, sol::this_state state) -> sol::object {
                    sol::state_view view(state);
                    sol::userdata target = sol::make_object(view, &ref.get()).template as<sol::userdata>();
                    sol::object value = target[key];
                    if (value.get_type() == sol::type::function) {
                        // a method: call it on the live target instead of on the proxy
                        auto method = value.as<sol::protected_function>();
                        return sol::make_object(view,
                            [ref, method](sol::variadic_args args, sol::this_state callState) mutable {
                                std::vector<sol::object> rest;
                                for (std::size_t index = 1; index < args.size(); ++index) {
                                    rest.push_back(args.get<sol::object>(static_cast<int>(index)));
                                }
                                auto result = method(&ref.get(), sol::as_args(rest));
                                if (!result.valid()) {
                                    const sol::error error = result;
                                    throw std::runtime_error(error.what());
                                }
                                sol::state_view callView(callState);
                                sol::variadic_results values;
                                for (auto&& item : result) {
                                    values.push_back(copyIfValueType(callView, item.template get<sol::object>()));
                                }
                                return values;
                            });
                    }
                    return copyIfValueType(view, value);
                };
            refType[sol::meta_function::new_index] =
                [](const Ref& ref, sol::object key, sol::object value, sol::this_state state) {
                    sol::state_view view(state);
                    sol::userdata target = sol::make_object(view, &ref.get()).template as<sol::userdata>();
                    target[key] = value;
                };
        }
    }

    // the ComponentRef_<name> type; returned so the caller can add parts (see PartRef)
    template<typename T>
    sol::usertype<ComponentRef<T>> bind_component_ref(sol::state& lua, const std::string& name) {
        using Ref = ComponentRef<T>;
        auto refType = lua.new_usertype<Ref>("ComponentRef_" + name, sol::no_constructor);
        refType["is_valid"] = &Ref::valid;
        refType["entity"] = sol::readonly_property([](const Ref& ref) { return ref.entity; });
        detail::bind_live_access(refType);
        return refType;
    }

    // the PartRef_<name> type, for the parts of components Lua can get
    template<typename Part>
    void bind_part_ref(sol::state& lua, const std::string& name) {
        using Ref = PartRef<Part>;
        auto refType = lua.new_usertype<Ref>("PartRef_" + name, sol::no_constructor);
        refType["is_valid"] = &Ref::valid;
        detail::bind_live_access(refType);
    }

    // ecs:add_/has_/get_/remove_/entities_with_/for_each_<name> for component T. Returns
    // the reference type, to which the caller may add parts.
    template<typename T>
    sol::usertype<ComponentRef<T>> bind_component_access(sol::state& lua, sol::usertype<ecs::ECS>& ecsType,
                                                         const std::string& name) {
        using Ref = ComponentRef<T>;
        auto refType = bind_component_ref<T>(lua, name);
        // the entity's own component if it has one already: add never resets it (ECS5)
        ecsType["add_" + name] = [](ecs::ECS& ecs, ecs::Entity entity) -> Ref {
            if (!ecs.isEntityAlive(entity)) throw std::runtime_error("add on a dead entity");
            if (!ecs.hasComponent<T>(entity)) (void)ecs.addComponent<T>(entity);
            return Ref{&ecs, entity};
        };
        ecsType["has_" + name] = [](ecs::ECS& ecs, ecs::Entity entity) {
            return ecs.hasComponent<T>(entity);
        };
        ecsType["get_" + name] = [name](ecs::ECS& ecs, ecs::Entity entity) -> Ref {
            if (!ecs.hasComponent<T>(entity)) {
                throw std::runtime_error("entity has no " + name + " component");
            }
            return Ref{&ecs, entity};
        };
        ecsType["remove_" + name] = [](ecs::ECS& ecs, ecs::Entity entity) {
            ecs.removeComponent<T>(entity);
        };
        ecsType["entities_with_" + name] = [](ecs::ECS& ecs) {
            std::vector<ecs::Entity> entities;
            ecs.forEach<T>([&entities](ecs::Entity entity, T&) {
                entities.push_back(entity);
            });
            return sol::as_table(entities);
        };
        // The entity list is copied first, so the callback may add or remove
        // components and entities. Entities that died during the loop are skipped.
        ecsType["for_each_" + name] = [name](ecs::ECS& ecs, sol::protected_function callback) {
            std::vector<ecs::Entity> entities;
            ecs.forEach<T>([&entities](ecs::Entity entity, T&) {
                entities.push_back(entity);
            });
            for (const auto entity : entities) {
                if (!ecs.hasComponent<T>(entity)) continue;
                const auto result = callback(entity, Ref{&ecs, entity});
                if (!result.valid()) {
                    const sol::error error = result;
                    throw std::runtime_error("for_each_" + name + " callback failed: " + error.what());
                }
            }
        };
        return refType;
    }
}

#endif //METEORSHIP_LUA_COMPONENT_REFS_H
