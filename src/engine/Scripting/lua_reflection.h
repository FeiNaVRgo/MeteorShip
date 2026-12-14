#ifndef METEORSHIP_LUA_REFLECTION_H
#define METEORSHIP_LUA_REFLECTION_H

// Clang (and so CLion's clangd) can't parse reflection yet, so it only sees
// declarations of the reflection-based binders (see the #else below). The game itself
// is always built by GCC.

#include "engine/Scripting/lua_finalizers.h"
#include "engine/Scripting/sol_optional_compat.h"

#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include "engine/Core/Reflection.h"
#include "engine/ECS/ComponentMark.h" // MS_LUA_HIDDEN fields are left out

namespace ms::engine::scripting {
    inline std::string to_lua_snake_case(const std::string_view name) {
        return core::toSnakeCase(name);
    }

    inline std::string reflected_lua_name(std::string_view name) {
        return std::string(name);
    }

#if defined(__cpp_impl_reflection)
    namespace detail {
        template<typename Members>
        consteval std::size_t reflected_method_count(const Members& members, std::string_view name) {
            std::size_t count = 0;
            for (const auto member : members) {
                if (std::meta::is_function(member) && std::meta::has_identifier(member) &&
                    std::meta::is_public(member) && !std::meta::is_special_member_function(member) &&
                    !std::meta::is_function_template(member) && !std::meta::is_operator_function(member) &&
                    !std::meta::is_static_member(member) && !std::meta::is_deleted(member) &&
                    std::meta::identifier_of(member) == name) {
                    ++count;
                }
            }
            return count;
        }
    }

    template<typename T, typename NameTransform = decltype(&reflected_lua_name)>
    void bind_reflected_fields(sol::usertype<T>& usertype, NameTransform name_transform = reflected_lua_name) {
        static constexpr auto fields = std::define_static_array(
            std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));

        template for (constexpr auto field : fields) {
            if constexpr (std::meta::has_identifier(field) && std::meta::is_public(field) &&
                          !std::meta::is_bit_field(field) &&
                          std::meta::annotations_of_with_type(field, ^^ecs::LuaHidden).empty()) {
                usertype[name_transform(std::meta::identifier_of(field))] = &[:field:];
            }
        }
    }

    template<typename T, typename NameTransform = decltype(&to_lua_snake_case)>
    void bind_reflected_methods(sol::usertype<T>& usertype, NameTransform name_transform = to_lua_snake_case) {
        static constexpr auto members = std::define_static_array(
            std::meta::members_of(^^T, std::meta::access_context::current()));

        template for (constexpr auto member : members) {
            if constexpr (std::meta::is_function(member) && std::meta::has_identifier(member) &&
                          std::meta::is_public(member) && !std::meta::is_special_member_function(member) &&
                          !std::meta::is_function_template(member) && !std::meta::is_operator_function(member) &&
                          !std::meta::is_static_member(member) && !std::meta::is_deleted(member)) {
                constexpr auto name = std::meta::identifier_of(member);
                if constexpr (detail::reflected_method_count(members, name) == 1) {
                    usertype[std::string(name_transform(name))] = &[:member:];
                }
            }
        }
    }

#else
    // clangd only: declared, never defined
    template<typename T, typename NameTransform = decltype(&reflected_lua_name)>
    void bind_reflected_fields(sol::usertype<T>& usertype, NameTransform name_transform = reflected_lua_name);

    template<typename T, typename NameTransform = decltype(&to_lua_snake_case)>
    void bind_reflected_methods(sol::usertype<T>& usertype, NameTransform name_transform = to_lua_snake_case);
#endif

    template<typename T>
    sol::usertype<T> new_reflected_view(sol::state& lua, std::string_view type_name) {
        auto usertype = lua.new_usertype<T>(std::string(type_name), sol::no_constructor);
        drop_noop_finalizer<T>(lua);
        bind_reflected_fields(usertype, to_lua_snake_case);
        return usertype;
    }

    template<typename T>
    sol::usertype<T> bind_reflected_event(sol::state& lua, sol::table& events) {
        const std::string event_name(core::typeIdentifier<T>());
        const std::string type_name = event_name + "Event";
        auto usertype = new_reflected_view<T>(lua, type_name);
        events[event_name] = lua.get<sol::object>(type_name);
        return usertype;
    }

    template<typename... Events>
    void bind_reflected_events(sol::state& lua, sol::table& events) {
        (bind_reflected_event<Events>(lua, events), ...);
    }

#if defined(__cpp_impl_reflection)
    template<typename Enum>
    auto bind_reflected_enum(sol::state& lua, std::string_view name) {
        static constexpr auto enumerators = std::define_static_array(std::meta::enumerators_of(^^Enum));

        [&]<std::size_t... Indices>(std::index_sequence<Indices...>) {
            lua.new_enum<Enum, false>(
                name,
                {std::pair<sol::string_view, Enum>{std::meta::identifier_of(enumerators[Indices]), [:enumerators[Indices]:]}...});
        }(std::make_index_sequence<enumerators.size()>{});

        return lua.get<sol::table>(std::string(name));
    }
#else
    // clangd only: declared, never defined
    template<typename Enum>
    sol::table bind_reflected_enum(sol::state& lua, std::string_view name);
#endif

    template<typename T, typename... Args>
    sol::usertype<T> new_reflected_usertype(sol::state& lua, std::string_view name, Args&&... args) {
        auto usertype = lua.new_usertype<T>(std::string(name), std::forward<Args>(args)...);
        drop_noop_finalizer<T>(lua);
        bind_reflected_fields(usertype);
        return usertype;
    }

    template<typename T, typename... Args>
    sol::usertype<T> new_reflected_usertype_snake_case(sol::state& lua, std::string_view name, Args&&... args) {
        auto usertype = lua.new_usertype<T>(std::string(name), std::forward<Args>(args)...);
        drop_noop_finalizer<T>(lua);
        bind_reflected_fields(usertype, to_lua_snake_case);
        return usertype;
    }
}

#endif // METEORSHIP_LUA_REFLECTION_H
