#ifndef METEORSHIP_COMPONENTREGISTRY_H
#define METEORSHIP_COMPONENTREGISTRY_H

// Binds every marked component (engine/ECS/ComponentMark.h) for Lua, with its marked
// helpers (engine/Scripting/LuaHelpers.h), found by walking a namespace at compile time:
// no list of components anywhere. For each one it makes
//   - its Lua type (lua_type, or its name): its public fields as the mark says, its
//     methods if asked, a default constructor when it has one;
//   - ecs:add_/has_/get_/remove_/entities_with_/for_each_<lua_name> and the reference
//     ecs:get_ gives (engine/Scripting/lua_component_refs.h);
//   - an entry in the `types` table under its C++ name (Lua's components.Drawable);
// then calls the helpers marked for it.
//
// Reflection only sees what the file doing the walk includes, so that file includes
// every marked header (the game's is made by cmake/FindMarkedHeaders.cmake). Binding a
// component costs a few hundred MB of compiler memory, so the work is split: the walk
// numbers the components, and bind_marked_components<Root, Shard, Shards> binds those
// whose number % Shards == Shard. Each shard is its own .cpp file.

#include "engine/Scripting/sol_optional_compat.h"

#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Core/Reflection.h"
#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/ECS.h"
#include "engine/Scripting/LuaHelpers.h"
#include "engine/Scripting/lua_component_refs.h"
#include "engine/Scripting/lua_finalizers.h"
#include "engine/Scripting/lua_reflection.h"

namespace ms::engine::scripting {
#if defined(__cpp_impl_reflection)
    namespace registry {
        struct Found {
            std::vector<std::meta::info> components;
            std::vector<std::meta::info> helpers;
        };

        consteval bool marked(const std::meta::info entity, const std::meta::info mark) {
            return !std::meta::annotations_of_with_type(entity, mark).empty();
        }

        consteval void walk(const std::meta::info space, Found& found) {
            for (const auto member : std::meta::members_of(space, std::meta::access_context::unchecked())) {
                if (std::meta::is_namespace(member)) {
                    if (!std::meta::is_namespace_alias(member)) walk(member, found);
                } else if (std::meta::is_type(member) && !std::meta::is_type_alias(member) &&
                           std::meta::is_class_type(member)) {
                    if (marked(member, ^^ecs::Component)) found.components.push_back(member);
                } else if (std::meta::is_function(member) && marked(member, ^^LuaHelpers)) {
                    found.helpers.push_back(member);
                }
            }
        }

        consteval Found find(const std::meta::info root) {
            Found found;
            walk(root, found);
            return found;
        }

        consteval std::vector<std::meta::info> components(const std::meta::info root) { return find(root).components; }
        consteval std::vector<std::meta::info> helpers(const std::meta::info root) { return find(root).helpers; }

        // a helper's last parameter: sol::usertype<T>& or sol::usertype<ComponentRef<T>>&
        consteval std::meta::info helperTypeArgument(const std::meta::info helper) {
            const auto parameters = std::meta::parameters_of(helper);
            if (parameters.empty() || parameters.size() > 2) {
                throw std::meta::exception(u8"an MS_LUA_HELPERS function takes ([sol::state&,] sol::usertype<...>&)", helper);
            }
            const auto usertype = std::meta::dealias(std::meta::remove_cvref(std::meta::type_of(parameters.back())));
            if (!std::meta::has_template_arguments(usertype) ||
                std::meta::template_of(usertype) != ^^sol::basic_usertype) {
                throw std::meta::exception(u8"an MS_LUA_HELPERS function's last parameter must be a sol::usertype<...>&", helper);
            }
            return std::meta::dealias(std::meta::template_arguments_of(usertype)[0]);
        }

        // true: the helper is for what ecs:get_ gives (ComponentRef<T>), not for T itself
        consteval bool helperForReference(const std::meta::info helper) {
            const auto argument = helperTypeArgument(helper);
            return std::meta::has_template_arguments(argument) && std::meta::template_of(argument) == ^^ComponentRef;
        }

        // the component a helper is for
        consteval std::meta::info helperComponent(const std::meta::info helper) {
            const auto argument = helperTypeArgument(helper);
            return helperForReference(helper) ? std::meta::dealias(std::meta::template_arguments_of(argument)[0]) : argument;
        }

        consteval bool takesState(const std::meta::info helper) { return std::meta::parameters_of(helper).size() == 2; }

        consteval ecs::Component markOf(const std::meta::info component) {
            return std::meta::extract<ecs::Component>(std::meta::annotations_of_with_type(component, ^^ecs::Component)[0]);
        }

        template<std::meta::info Helper, typename Type>
        void callHelper(sol::state& lua, Type& type) {
            if constexpr (takesState(Helper)) [:Helper:](lua, type);
            else [:Helper:](type);
        }

        template<std::meta::info Root>
        consteval bool everyHelperHasComponent() {
            for (const auto helper : helpers(Root)) {
                bool found = false;
                for (const auto component : components(Root)) found = found || component == helperComponent(helper);
                if (!found) {
                    throw std::meta::exception(u8"an MS_LUA_HELPERS function is for a type that isn't marked MS_COMPONENT", helper);
                }
            }
            return true;
        }

        template<std::meta::info Root, std::meta::info Info>
        void bindOne(sol::state& lua, sol::usertype<ecs::ECS>& ecsType, sol::table& types) {
            using T = typename [:Info:];
            static constexpr auto mark = markOf(Info);
            static constexpr auto helpers = std::define_static_array(registry::helpers(Root));
            const std::string identifier(std::meta::identifier_of(Info));
            const std::string typeName = mark.lua_type.empty() ? identifier : std::string(mark.lua_type.view());
            const std::string name = mark.lua_name.empty() ? core::toSnakeCase(identifier) : std::string(mark.lua_name.view());

            auto valueType = [&] {
                if constexpr (std::is_default_constructible_v<T>) return lua.new_usertype<T>(typeName, sol::constructors<sol::types<>>());
                else return lua.new_usertype<T>(typeName, sol::no_constructor);
            }();
            drop_noop_finalizer<T>(lua);
            if constexpr (mark.fields == ecs::LuaFields::SnakeCase) bind_reflected_fields(valueType, to_lua_snake_case);
            else if constexpr (mark.fields == ecs::LuaFields::AsWritten) bind_reflected_fields(valueType);
            if constexpr (mark.methods) bind_reflected_methods(valueType);
            template for (constexpr auto helper : helpers) {
                if constexpr (helperComponent(helper) == Info && !helperForReference(helper)) callHelper<helper>(lua, valueType);
            }

            auto referenceType = bind_component_access<T>(lua, ecsType, name);
            template for (constexpr auto helper : helpers) {
                if constexpr (helperComponent(helper) == Info && helperForReference(helper)) callHelper<helper>(lua, referenceType);
            }

            types[identifier] = lua.get<sol::object>(typeName);
        }

        template<std::meta::info Root, std::meta::info Info, bool InShard>
        void bindIf(sol::state& lua, sol::usertype<ecs::ECS>& ecsType, sol::table& types) {
            if constexpr (InShard) bindOne<Root, Info>(lua, ecsType, types);
        }
    }

    // binds the marked components under Root whose number % Shards == Shard
    template<std::meta::info Root, std::size_t Shard, std::size_t Shards>
    void bind_marked_components(sol::state& lua, sol::usertype<ecs::ECS>& ecsType, sol::table& types) {
        static_assert(Shard < Shards);
        static_assert(registry::everyHelperHasComponent<Root>());
        static constexpr auto components = std::define_static_array(registry::components(Root));
        [&]<std::size_t... Index>(std::index_sequence<Index...>) {
            (registry::bindIf<Root, components[Index], Index % Shards == Shard>(lua, ecsType, types), ...);
        }(std::make_index_sequence<components.size()>{});
    }

    // how many components are marked under Root (for a test or a log line)
    template<std::meta::info Root>
    consteval std::size_t marked_component_count() {
        return registry::components(Root).size();
    }
#endif
}

#endif // METEORSHIP_COMPONENTREGISTRY_H
