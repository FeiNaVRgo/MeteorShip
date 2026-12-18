#ifndef METEORSHIP_COMPONENTINFO_H
#define METEORSHIP_COMPONENTINFO_H

// The component registry: a description of every marked component (engine/ECS/ComponentMark.h)
// that code without the C++ type can work from: its fields with their offsets and types,
// its methods, how to make, copy and destroy one, its pool. The Lua bindings make every
// component's Lua type from it (engine/Scripting/LuaComponents.h); saves or an editor
// could use it the same way.
//
// A marked type is described the first time C++ uses it as a component: every way into
// a pool goes through BasicComponentManager::pool<T>(), which names
// detail::registered<T>, and that variable's initializer adds the description before
// main runs. So a component C++ never uses isn't in the registry (and can't be used from
// Lua either: Lua names it with an error saying so). One only Lua uses is named once in
// a .cpp with MS_USE_COMPONENT(T) (below). Building a description costs ~0.2 s of compile time in each file that uses
// the component, and nothing at run time after startup.

#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <cstddef>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/Core/Reflection.h"
#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/Entity.h"
#include "engine/ECS/SparseSet.h"

namespace ms::engine::ecs {
    struct ComponentFieldInfo {
        std::string_view name;           // as written in C++
        std::string luaName;             // as the mark says (snake_case or as written)
        std::size_t offset = 0;
        const std::type_info* type = nullptr;
        std::string_view typeName;       // for messages: "sf::Vector2<float>"
        std::size_t enumSize = 0;        // an enum: the size of its underlying integer (0: not an enum)
        bool enumSigned = false;
    };

    struct ComponentMethodInfo {
        std::string luaName;                          // snake_case
        const std::type_info* result = nullptr;       // nullptr: returns nothing
        std::vector<const std::type_info*> arguments; // each passed as its plain type (no const, no &)
        // Calls it on `object`; arguments[i] points to an argument of that type, result
        // (unused for void) to a value of the result type, which it assigns.
        void (*invoke)(void* object, void* const* arguments, void* result) = nullptr;
    };

    // how to make, copy and destroy a value of some type, given only memory for it
    struct ValueOps {
        std::size_t size = 0;
        std::size_t alignment = 0;
        void (*construct)(void* at) = nullptr; // nullptr: no default constructor
        void (*copy)(void* at, const void* from) = nullptr;
        void (*destroy)(void* value) = nullptr;
        bool triviallyDestructible = false;
    };

    struct ComponentInfo {
        ComponentType id = 0;
        const std::type_info* type = nullptr;
        std::string_view name;      // as written: "GravityWell"
        std::string_view fullName;  // "ms::world::GravityWell"
        std::string luaName;        // ecs:get_<luaName>
        std::string luaType;        // its Lua type's global name
        ValueOps ops;
        std::unique_ptr<IComponentPool> (*makePool)() = nullptr;
        std::vector<ComponentFieldInfo> fields;
        std::vector<ComponentMethodInfo> methods;
        LuaHelper luaHelper = nullptr;
    };

    class ComponentRegistry {
        std::vector<std::unique_ptr<const ComponentInfo>> all;
        std::unordered_map<std::type_index, const ComponentInfo*> byType;

    public:
        static ComponentRegistry& instance() {
            static ComponentRegistry registry;
            return registry;
        }

        const ComponentInfo& add(std::unique_ptr<const ComponentInfo> info) {
            const auto& added = *all.emplace_back(std::move(info));
            byType.emplace(*added.type, &added);
            return added;
        }

        // every described component, in the order they were described
        [[nodiscard]] const std::vector<std::unique_ptr<const ComponentInfo>>& components() const { return all; }

        // the description of the component of this C++ type; nullptr when there is none
        [[nodiscard]] const ComponentInfo* find(const std::type_info& type) const {
            const auto found = byType.find(type);
            return found == byType.end() ? nullptr : found->second;
        }
    };

    template<typename T>
    ValueOps valueOps() {
        ValueOps ops{.size = sizeof(T), .alignment = alignof(T)};
        if constexpr (std::is_default_constructible_v<T>) ops.construct = [](void* at) { new (at) T(); };
        if constexpr (std::is_copy_constructible_v<T>) {
            ops.copy = [](void* at, const void* from) { new (at) T(*static_cast<const T*>(from)); };
        }
        ops.destroy = [](void* value) { static_cast<T*>(value)->~T(); };
        ops.triviallyDestructible = std::is_trivially_destructible_v<T>;
        return ops;
    }

#if defined(__cpp_impl_reflection)
    namespace detail {
        template<typename T>
        consteval bool isMarkedComponent() {
            if constexpr (!std::is_class_v<T>) return false;
            else return !std::meta::annotations_of_with_type(^^T, ^^Component).empty();
        }

        template<typename T>
        consteval Component markOf() {
            return std::meta::extract<Component>(std::meta::annotations_of_with_type(^^T, ^^Component)[0]);
        }

        consteval bool usableField(const std::meta::info field) {
            return std::meta::has_identifier(field) && std::meta::is_public(field) && !std::meta::is_bit_field(field) &&
                   !scripting::hasMark<scripting::LuaHidden>(field);
        }

        // a type a method can take or give back through ComponentMethodInfo: made
        // with no arguments, then assigned
        consteval bool storable(const std::meta::info type) {
            const auto plain = std::meta::remove_cvref(type);
            return std::meta::is_default_constructible_type(plain) && std::meta::is_copy_assignable_type(plain) &&
                   !std::meta::is_pointer_type(plain) && !std::meta::is_rvalue_reference_type(type);
        }

        consteval bool usableMethod(const std::meta::info member, const std::vector<std::meta::info>& members) {
            if (!std::meta::is_function(member) || !std::meta::has_identifier(member) || !std::meta::is_public(member) ||
                std::meta::is_special_member_function(member) || std::meta::is_function_template(member) ||
                std::meta::is_operator_function(member) || std::meta::is_static_member(member) ||
                std::meta::is_deleted(member)) {
                return false;
            }
            std::size_t sameName = 0;
            for (const auto other : members) {
                if (std::meta::is_function(other) && std::meta::has_identifier(other) &&
                    std::meta::identifier_of(other) == std::meta::identifier_of(member)) {
                    ++sameName;
                }
            }
            if (sameName != 1) return false; // overloads: Lua couldn't tell them apart
            const auto result = std::meta::return_type_of(member);
            const bool returnsVoid = result == ^^void;
            if (!returnsVoid && !storable(result)) return false;
            for (const auto parameter : std::meta::parameters_of(member)) {
                if (!storable(std::meta::type_of(parameter))) return false;
            }
            return true;
        }

        template<typename T, std::meta::info Method>
        void invokeMethod(void* object, void* const* arguments, [[maybe_unused]] void* result) {
            static constexpr auto parameters = std::define_static_array(std::meta::parameters_of(Method));
            using Result = typename [:std::meta::return_type_of(Method):];
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                auto call = [&]() -> decltype(auto) {
                    return static_cast<T*>(object)->[:Method:](
                        *static_cast<std::remove_cvref_t<typename [:std::meta::type_of(parameters[I]):]>*>(arguments[I])...);
                };
                if constexpr (std::is_void_v<Result>) call();
                else *static_cast<std::remove_cvref_t<Result>*>(result) = call();
            }(std::make_index_sequence<parameters.size()>{});
        }

        template<typename T>
        std::unique_ptr<const ComponentInfo> describe() {
            static constexpr Component mark = markOf<T>();
            auto info = std::make_unique<ComponentInfo>();
            info->id = componentTypeId<T>();
            info->type = &typeid(T);
            info->name = std::meta::identifier_of(^^T);
            info->fullName = componentTypeName<T>();
            info->luaName = mark.lua_name.empty() ? core::toSnakeCase(info->name) : std::string(mark.lua_name.view());
            info->luaType = mark.lua_type.empty() ? std::string(info->name) : std::string(mark.lua_type.view());
            info->ops = valueOps<T>();
            info->makePool = []() -> std::unique_ptr<IComponentPool> { return std::make_unique<SparseSet<T>>(); };
            info->luaHelper = mark.lua;

            if constexpr (mark.fields != LuaFields::None) {
                static constexpr auto fields = std::define_static_array(
                    std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));
                template for (constexpr auto field : fields) {
                    if constexpr (usableField(field)) {
                        using Field = typename [:std::meta::type_of(field):];
                        constexpr std::string_view name = std::meta::identifier_of(field);
                        constexpr std::string_view marked = scripting::markedLuaName(field);
                        ComponentFieldInfo described{
                            .name = name,
                            .luaName = !marked.empty()                       ? std::string(marked)
                                       : mark.fields == LuaFields::SnakeCase ? core::toSnakeCase(name)
                                                                             : std::string(name),
                            .offset = std::meta::offset_of(field).bytes,
                            .type = &typeid(Field),
                            .typeName = std::meta::display_string_of(std::meta::type_of(field)),
                        };
                        if constexpr (std::is_enum_v<Field>) {
                            described.enumSize = sizeof(Field);
                            described.enumSigned = std::is_signed_v<std::underlying_type_t<Field>>;
                        }
                        info->fields.push_back(std::move(described));
                    }
                }
            }

            if constexpr (mark.methods) {
                static constexpr auto members = std::define_static_array(
                    std::meta::members_of(^^T, std::meta::access_context::unchecked()));
                template for (constexpr auto member : members) {
                    if constexpr (usableMethod(member, std::vector<std::meta::info>(members.begin(), members.end()))) {
                        ComponentMethodInfo method{.luaName = core::toSnakeCase(std::meta::identifier_of(member)),
                                                   .invoke = &invokeMethod<T, member>};
                        using Result = typename [:std::meta::return_type_of(member):];
                        if constexpr (!std::is_void_v<Result>) method.result = &typeid(std::remove_cvref_t<Result>);
                        static constexpr auto parameters = std::define_static_array(std::meta::parameters_of(member));
                        template for (constexpr auto parameter : parameters) {
                            method.arguments.push_back(&typeid(std::remove_cvref_t<typename [:std::meta::type_of(parameter):]>));
                        }
                        info->methods.push_back(std::move(method));
                    }
                }
            }
            return info;
        }

        // set before main runs for every marked T that is used as a component
        template<typename T>
        inline const ComponentInfo* const registered = &ComponentRegistry::instance().add(describe<T>());
    }

    // true for a type marked MS_COMPONENT (engine/ECS/ComponentMark.h)
    template<typename T>
    consteval bool isMarkedComponent() { return detail::isMarkedComponent<T>(); }

    // the description of a marked component C++ uses (no reflection: always nullptr)
    template<typename T>
    [[nodiscard]] const ComponentInfo* componentInfo() {
        if constexpr (detail::isMarkedComponent<T>()) return detail::registered<T>;
        else return nullptr;
    }

    // what every way into T's pool calls, so a marked T is described
    template<typename T>
    void noteComponentUse() {
        if constexpr (detail::isMarkedComponent<T>()) (void)detail::registered<T>;
    }
#else
    template<typename T>
    consteval bool isMarkedComponent() { return false; }
    template<typename T>
    [[nodiscard]] const ComponentInfo* componentInfo() { return nullptr; }
    template<typename T>
    void noteComponentUse() {}
#endif
}

// For a marked component no C++ code uses, only Lua: registers it as if C++ used it.
// Write it once at namespace scope in a .cpp that is linked in: one of the game's own, or
// the file with the component's Lua helper (the mark names the helper, which pulls that
// file in). A .cpp in a static library that nothing else needs is left out, and so is
// this line.
//   MS_USE_COMPONENT(game::Tag);
#define MS_USE_COMPONENT_CONCAT_INNER(a, b) a##b
#define MS_USE_COMPONENT_CONCAT(a, b) MS_USE_COMPONENT_CONCAT_INNER(a, b)
#if defined(__cpp_impl_reflection)
// taking registered<T>'s address instantiates it, and with it the initializer that adds T
#define MS_USE_COMPONENT(...)                                                                          \
    static_assert(::ms::engine::ecs::isMarkedComponent<__VA_ARGS__>(),                                \
                  "MS_USE_COMPONENT takes a type marked MS_COMPONENT");                                 \
    namespace {                                                                                       \
        [[maybe_unused]] constinit const void* const MS_USE_COMPONENT_CONCAT(msUseComponent_, __COUNTER__) = \
            &::ms::engine::ecs::detail::registered<__VA_ARGS__>;                                      \
    }                                                                                                 \
    static_assert(true)
#else
#define MS_USE_COMPONENT(...) static_assert(true)
#endif

#endif // METEORSHIP_COMPONENTINFO_H
