#ifndef METEORSHIP_LUAMARKS_H
#define METEORSHIP_LUAMARKS_H

// Marks on a field that say how Lua sees it, wherever reflection makes the binding: a
// component's fields (engine/ECS/ComponentMark.h), a struct bound with bind_struct or
// bind_view, an options table read with read_options, a table made with to_table
// (engine/Scripting/LuaBind.h).
//
//   struct DamageContext {
//       engine::World& world;
//       engine::ecs::Entity entity{};
//       MS_LUA_MAYBE engine::ecs::Entity source = engine::ecs::NullEntity; // nil in Lua when none
//       MS_LUA_NAME("spread") float spreadDegrees = 0.f;                    // context.spread
//       MS_LUA_WRITABLE float cooldown = 0.f;                               // a hook may set it
//       MS_LUA_HIDDEN bool open = true;                                     // Lua doesn't see it
//   };
//
// Like the component marks, these are C++26 annotations that only GCC reads; for clang
// (clangd in an IDE) they are empty. This header needs no sol: a game header with
// structs Lua sees includes only this.

#if defined(__cpp_impl_reflection)
#include <meta>
#endif
#include <string_view>

#include "engine/Core/MarkName.h"

namespace ms::engine::scripting {
    // how a struct's public fields are named in Lua (a component's mark, bind_struct...)
    enum class LuaFields {
        SnakeCase, // lowColor as low_color (the usual Lua spelling)
        AsWritten, // maxAcceleration as maxAcceleration (kept for older scripts)
        None,      // none: a helper binds what Lua sees
    };

    // a field Lua doesn't see
    struct LuaHidden {};

    // the field's Lua name, instead of its C++ name in snake_case (or as written)
    struct LuaName {
        core::MarkName name;
    };

    // a field scripts may set even where the struct is read-only (a hook's context)
    struct LuaWritable {};

    // an Entity field that may be NullEntity: Lua gets nil for that. (Entity is an alias
    // of an integer, which reflection can't tell from any other, so it takes a mark.)
    struct LuaMaybe {};

#if defined(__cpp_impl_reflection)
    // what the marks say of a field, for the code that binds it
    template<typename Mark>
    consteval bool hasMark(const std::meta::info field) {
        return !std::meta::annotations_of_with_type(field, ^^Mark).empty();
    }

    // the name MS_LUA_NAME gives the field; empty without one
    consteval std::string_view markedLuaName(const std::meta::info field) {
        const auto marks = std::meta::annotations_of_with_type(field, ^^LuaName);
        if (marks.empty()) return {};
        return std::define_static_string(std::meta::extract<LuaName>(marks[0]).name.view());
    }
#endif
}

#if defined(__cpp_impl_reflection)
#define MS_LUA_HIDDEN [[=::ms::engine::scripting::LuaHidden{}]]
#define MS_LUA_NAME(name) [[=::ms::engine::scripting::LuaName{name}]]
#define MS_LUA_WRITABLE [[=::ms::engine::scripting::LuaWritable{}]]
#define MS_LUA_MAYBE [[=::ms::engine::scripting::LuaMaybe{}]]
#else
#define MS_LUA_HIDDEN
#define MS_LUA_NAME(name)
#define MS_LUA_WRITABLE
#define MS_LUA_MAYBE
#endif

#endif //METEORSHIP_LUAMARKS_H
