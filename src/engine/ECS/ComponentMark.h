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
//
// MS_LUA_HIDDEN keeps one field away from Lua (a std::function, a handle, a list a
// helper hands out by index). `.lua` names a function that adds what fields alone don't
// give (methods, read-only properties, constructors): declare it before the struct and
// define it in a *_bindings.cpp (engine/Scripting/LuaComponent.h). Anything that uses the
// component then links that file, so the helper can't be left out.
//
// The marks are C++26 annotations, which only GCC reads; for clang (and so clangd in an
// IDE) they are empty, so a marked header still reads as plain C++ there.

#include <cstddef>
#include <string_view>

namespace ms::engine::scripting {
    class LuaComponent; // engine/Scripting/LuaComponent.h
}

namespace ms::engine::ecs {
    // A name fixed at compile time. An annotation can't hold a string literal (it isn't a
    // constant a template could take), so the mark keeps the characters themselves.
    struct MarkName {
        static constexpr std::size_t Capacity = 40;
        char text[Capacity]{};

        consteval MarkName() = default;
        template<std::size_t N>
        consteval MarkName(const char (&name)[N]) { // NOLINT(google-explicit-constructor): .lua_type = "Name"
            if (N > Capacity) throw "a component's Lua name is too long for MarkName";
            for (std::size_t i = 0; i + 1 < N; ++i) text[i] = name[i];
        }

        [[nodiscard]] constexpr std::string_view view() const { return text; }
        [[nodiscard]] constexpr bool empty() const { return text[0] == '\0'; }
    };

    // how a component's public fields show in Lua
    enum class LuaFields {
        SnakeCase, // lowColor as low_color (the usual Lua spelling)
        AsWritten, // maxAcceleration as maxAcceleration (kept for older scripts)
        None,      // none: its helper binds what Lua sees
    };

    // adds to a component's Lua type; see engine/Scripting/LuaComponent.h
    using LuaHelper = void (*)(scripting::LuaComponent& type);

    // the component mark; see the top of this file
    struct Component {
        MarkName lua_name{};                     // ecs:get_<lua_name>; empty: its name in snake_case
        MarkName lua_type{};                     // its Lua type; empty: its name
        LuaFields fields = LuaFields::SnakeCase;
        bool methods = false;                    // its public methods too, in snake_case
        LuaHelper lua = nullptr;                 // adds the rest; see the top of this file
    };

    // a field Lua doesn't see
    struct LuaHidden {};
}

namespace ms {
    // so a mark anywhere in ms can say .fields = LuaFields::None
    using engine::ecs::LuaFields;
}

#if defined(__cpp_impl_reflection)
#define MS_COMPONENT [[=::ms::engine::ecs::Component{}]]
#define MS_COMPONENT_WITH(...) [[=::ms::engine::ecs::Component{__VA_ARGS__}]]
#define MS_LUA_HIDDEN [[=::ms::engine::ecs::LuaHidden{}]]
#else
#define MS_COMPONENT
#define MS_COMPONENT_WITH(...)
#define MS_LUA_HIDDEN
#endif

#endif // METEORSHIP_COMPONENTMARK_H
