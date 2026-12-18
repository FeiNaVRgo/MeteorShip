#ifndef METEORSHIP_COMPONENTMARK_H
#define METEORSHIP_COMPONENTMARK_H

// Marks a struct as a component scripts can use. Nothing else is needed: the first time
// C++ uses a marked type as a component (in any world), the ECS describes it in the
// component registry (engine/ECS/ComponentInfo.h), and the Lua bindings give every
// described component its Lua type and ecs:get_/add_/has_/remove_/entities_with_/
// for_each_<name> (engine/Scripting/LuaComponents.h). No list, no build step.
//
//   struct MS_COMPONENT GravityLens { float radius = 2.f; ... };   // ecs:get_gravity_lens, lens.radius
//   struct MS_COMPONENT_WITH(.lua_type = "SceneComponent") Scene {};
//   struct MS_COMPONENT_WITH(.fields = LuaFields::None, .lua = &lua_body_helpers) Body { ... };
//   struct MS_COMPONENT_WITH(.save = true) Health { ... };        // kept when its entity is saved
//
// MS_LUA_HIDDEN keeps one field away from Lua (a std::function, a handle, a list a
// helper hands out by index), MS_LUA_NAME gives one another Lua name (the field marks are
// in engine/Scripting/LuaMarks.h). `.lua` names a function that adds what fields alone
// don't give (methods, read-only properties, constructors): declare it before the struct
// and define it in a *_bindings.cpp (engine/Scripting/LuaComponent.h). Anything that uses
// the component then links that file, so the helper can't be left out.
//
// The marks are C++26 annotations, which only GCC reads; for clang (and so clangd in an
// IDE) they are empty, so a marked header still reads as plain C++ there.

#include "engine/Core/MarkName.h"
// the field marks (MS_LUA_HIDDEN, MS_LUA_NAME..., MS_NOT_SAVED) components use too
#include "engine/Saves/SaveMarks.h"
#include "engine/Scripting/LuaMarks.h"

namespace ms::engine::scripting {
    class LuaComponent; // engine/Scripting/LuaComponent.h
}

namespace ms::engine::ecs {
    using core::MarkName; // engine/Core/MarkName.h

    // how a component's public fields show in Lua (engine/Scripting/LuaMarks.h)
    using scripting::LuaFields;

    // adds to a component's Lua type; see engine/Scripting/LuaComponent.h
    using LuaHelper = void (*)(scripting::LuaComponent& type);

    // the component mark; see the top of this file
    struct Component {
        MarkName lua_name{};                     // ecs:get_<lua_name>; empty: its name in snake_case
        MarkName lua_type{};                     // its Lua type; empty: its name
        LuaFields fields = LuaFields::SnakeCase;
        bool methods = false;                    // its public methods too, in snake_case
        LuaHelper lua = nullptr;                 // adds the rest; see the top of this file
        // a save keeps it: every public field but MS_NOT_SAVED ones (engine/Saves/SavedFields.h),
        // written and read for an entity by engine/Saves/SavedEntity.h
        bool save = false;
    };
}

namespace ms {
    // so a mark anywhere in ms can say .fields = LuaFields::None
    using engine::scripting::LuaFields;
}

#if defined(__cpp_impl_reflection)
#define MS_COMPONENT [[=::ms::engine::ecs::Component{}]]
#define MS_COMPONENT_WITH(...) [[=::ms::engine::ecs::Component{__VA_ARGS__}]]
#else
#define MS_COMPONENT
#define MS_COMPONENT_WITH(...)
#endif

#endif // METEORSHIP_COMPONENTMARK_H
