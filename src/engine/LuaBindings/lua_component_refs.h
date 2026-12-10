#ifndef METEORSHIP_LUA_COMPONENT_REFS_H
#define METEORSHIP_LUA_COMPONENT_REFS_H

// What Lua gets for a component (ecs:get_<name>, ecs:add_<name>) and for the parts of
// one it may keep (a Drawable's sprite): references that hold how to find the thing, not
// a pointer to it, so a script can never touch memory that moved or was freed. Kept out
// of lua_game_bindings.h so the tests can bind components of their own.

#include <algorithm>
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
#include "engine/LuaBindings/lua_finalizers.h"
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

    // Reading a field through a reference runs for every enemy's behavior tree every step,
    // so it is written against the Lua C API: it makes no garbage beyond the value it
    // hands back, and takes no registry references. (The sol::object version it replaced
    // made three or four userdata per read and was most of what 20 enemies cost a step.)
    namespace detail {
        // Value types reached through a reference are handed to Lua as copies, so a script
        // can't keep a pointer into a component (ECS audit, ECS6). Writing ref.velocity = v
        // still works (it goes through __newindex), but ref.velocity.x = 5 changes only
        // the copy. Method results are copied the same way. A value sol pushed as a
        // value (a property that returns one) is already Lua's own and isn't copied again.
        template<typename V>
        void replaceWithCopy(lua_State* L, const int index) {
            const V* original = sol::stack::get<V*>(L, index);
            sol::stack::push(L, V(*original));
            lua_replace(L, index);
        }

        using CopyFunction = void (*)(lua_State*, int);
        template<typename V>
        inline constexpr CopyFunction copyOf = &replaceWithCopy<V>;

        // copies[metatable] = &copyOf<V>, for the two metatables sol gives references to V
        // (V& and const V&)
        template<typename V>
        void addReferenceMetatables(lua_State* L, const int copies) {
            for (const std::string* name : {&sol::usertype_traits<V*>::metatable(), &sol::usertype_traits<const V*>::metatable()}) {
                if (luaL_getmetatable(L, name->c_str()) != LUA_TTABLE) {
                    lua_pop(L, 1);
                    continue;
                }
                lua_pushlightuserdata(L, const_cast<CopyFunction*>(&copyOf<V>));
                lua_rawset(L, copies);
            }
        }

        // Pushes the table of copies, made the first time a reference is read in this Lua
        // state. The bindings are all made before any script runs (Game: lua_bind, then the
        // scripts), so every value type is bound by then.
        inline void pushValueCopies(lua_State* L) {
            static const char key = 0;
            if (lua_rawgetp(L, LUA_REGISTRYINDEX, &key) == LUA_TTABLE) return;
            lua_pop(L, 1);
            lua_newtable(L);
            const int copies = lua_gettop(L);
            addReferenceMetatables<sf::Vector2f>(L, copies);
            addReferenceMetatables<sf::Vector2i>(L, copies);
            addReferenceMetatables<sf::Vector2u>(L, copies);
            addReferenceMetatables<sf::Vector3f>(L, copies);
            addReferenceMetatables<sf::FloatRect>(L, copies);
            addReferenceMetatables<sf::IntRect>(L, copies);
            addReferenceMetatables<sf::Angle>(L, copies);
            addReferenceMetatables<sf::Color>(L, copies);
            addReferenceMetatables<sf::Vertex>(L, copies);
            addReferenceMetatables<sf::Sprite>(L, copies);
            lua_pushvalue(L, copies);
            lua_rawsetp(L, LUA_REGISTRYINDEX, &key);
        }

        // the value at `index` (an absolute index), replaced by a copy when it is a
        // reference to one of the value types
        inline void copyIfReference(lua_State* L, const int index) {
            if (lua_type(L, index) != LUA_TUSERDATA || !lua_getmetatable(L, index)) return;
            pushValueCopies(L);
            lua_insert(L, -2);
            lua_rawget(L, -2);
            const auto* copy = static_cast<const CopyFunction*>(lua_touserdata(L, -1));
            lua_pop(L, 2);
            if (copy) (*copy)(L, index);
        }

        // Pushes a userdata that sol takes for a T& to `target`. There is one per type in
        // each Lua state, pointed again on every use, so a read makes no garbage. It never
        // reaches a script: it is only indexed, or handed to a C++ method as self, right
        // after it was pointed (sol reads the pointer out of it before the method runs).
        template<typename T>
        void pushTarget(lua_State* L, T* target) {
            static const char key = 0;
            if (lua_rawgetp(L, LUA_REGISTRYINDEX, &key) == LUA_TUSERDATA) {
                *static_cast<T**>(sol::detail::align_usertype_pointer(lua_touserdata(L, -1))) = target;
                return;
            }
            lua_pop(L, 1);
            sol::stack::push(L, target);
            lua_pushvalue(L, -1);
            lua_rawsetp(L, LUA_REGISTRYINDEX, &key);
        }

        // a method found on a reference's target, called on the live target. Upvalues: the
        // reference, the method. Arguments: the reference (from ref:method(...)), the rest.
        // Wrapped in sol's trampoline, which turns a stale reference's throw into a Lua error.
        template<typename Ref>
        int callOnTarget(lua_State* L) {
            const int top = lua_gettop(L);
            auto* target = &sol::stack::get<const Ref&>(L, lua_upvalueindex(1)).get();
            lua_pushvalue(L, lua_upvalueindex(2));
            pushTarget(L, target);
            for (int index = 2; index <= top; ++index) lua_pushvalue(L, index);
            lua_call(L, std::max(top, 1), LUA_MULTRET);
            const int results = lua_gettop(L) - top;
            for (int index = top + 1; index <= lua_gettop(L); ++index) copyIfReference(L, index);
            return results;
        }

        // __index for a reference: the field of the live target (1: the reference, 2: the
        // key). Reached only for keys the reference type doesn't have itself (is_valid...).
        // A stale reference throws in get(), which sol's trampoline turns into a Lua error.
        template<typename Ref>
        int indexLive(lua_State* L) {
            auto* target = &sol::stack::get<const Ref&>(L, 1).get();
            pushTarget(L, target);
            lua_pushvalue(L, 2);
            lua_gettable(L, -2);
            lua_remove(L, -2);
            if (lua_type(L, -1) == LUA_TFUNCTION) {
                lua_pushvalue(L, 1);
                lua_insert(L, -2);
                lua_pushcclosure(L, &sol::detail::static_trampoline<&callOnTarget<Ref>>, 2);
                return 1;
            }
            copyIfReference(L, lua_gettop(L));
            return 1;
        }

        // __newindex for a reference (1: the reference, 2: the key, 3: the value)
        template<typename Ref>
        int newIndexLive(lua_State* L) {
            auto* target = &sol::stack::get<const Ref&>(L, 1).get();
            pushTarget(L, target);
            lua_pushvalue(L, 2);
            lua_pushvalue(L, 3);
            lua_settable(L, -3);
            return 0;
        }

        // __index and __newindex for a reference (ComponentRef, PartRef): each access finds
        // the target again through ref.get(), reads or writes it, and copies value types.
        template<typename Ref>
        void bind_live_access(sol::usertype<Ref>& refType) {
            refType[sol::meta_function::index] = &indexLive<Ref>;
            refType[sol::meta_function::new_index] = &newIndexLive<Ref>;
        }
    }

    // the ComponentRef_<name> type; returned so the caller can add parts (see PartRef)
    template<typename T>
    sol::usertype<ComponentRef<T>> bind_component_ref(sol::state& lua, const std::string& name) {
        using Ref = ComponentRef<T>;
        auto refType = lua.new_usertype<Ref>("ComponentRef_" + name, sol::no_constructor);
        drop_noop_finalizer<Ref>(lua);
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
