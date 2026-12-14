#ifndef METEORSHIP_LUACOMPONENTS_H
#define METEORSHIP_LUACOMPONENTS_H

// Every marked component in Lua, made from the component registry
// (engine/ECS/ComponentInfo.h) with no code per component. lua_components_bind gives each one
//   - ecs:add_/has_/get_/remove_/entities_with_/for_each_<lua_name>;
//   - a global type table (its lua_type) with .new() when it has a default constructor,
//     also found as components.<C++ name>;
//   - its fields (as its mark says, each in a type engine/Scripting/LuaValues.h knows), its
//     reflected methods if the mark asks, and whatever its helper adds (LuaComponent.h).
//
// Lua holds a component two ways, both full userdata with no pointer into a pool:
//   - a reference (ecs:get_x(e)): the entity and the world; every access finds the
//     component again, and raises a Lua error once it is gone. It has no finalizer, so
//     the thousands a fight makes each second cost the collector nothing (2026-12-10);
//   - a value (X.new(), or a helper handing one back): a copy Lua owns.
// Fields cross as copies: ref.velocity.x = 5 changes a copy; ref.velocity = v writes.

#include "engine/Scripting/sol_optional_compat.h"

#include <sol/sol.hpp>

#include "engine/ECS/ComponentInfo.h"
#include "engine/ECS/ECS.h"

namespace ms::engine::scripting {
    struct ComponentHandle {
        const ecs::ComponentInfo* info = nullptr;
        ecs::ECS* ecs = nullptr;               // a reference's world; nullptr for a value
        ecs::Entity entity = ecs::NullEntity;  // a reference's entity
        void* value = nullptr;                 // a value's own copy; nullptr for a reference

        [[nodiscard]] bool isReference() const { return value == nullptr; }
        // the component, or nullptr when a reference's component is gone
        [[nodiscard]] void* find() const;
        // the component; throws (a Lua error, through the bindings) when it is gone
        [[nodiscard]] void* object() const;
    };

    // Run once per Lua state, after the types fields use are bound (sf.*, enums) and
    // before any script. Throws when two components want the same Lua name.
    void lua_components_bind(sol::state& lua, sol::usertype<ecs::ECS>& ecsType);

    // the component handle at `index`; nullptr when it isn't one
    [[nodiscard]] ComponentHandle* component_handle(lua_State* L, int index);
    // The component the handle at `index` stands for, which must be `info`'s. Throws
    // when it isn't a handle of that component, or a reference whose component is gone.
    [[nodiscard]] void* component_object(lua_State* L, int index, const ecs::ComponentInfo& info);

    void push_component_reference(lua_State* L, const ecs::ComponentInfo& info, ecs::ECS& ecs, ecs::Entity entity);
    // a copy of `from` (an object of `info`'s type), owned by Lua
    void push_component_value(lua_State* L, const ecs::ComponentInfo& info, const void* from);
}

#endif // METEORSHIP_LUACOMPONENTS_H
