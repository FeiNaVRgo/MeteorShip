#ifndef METEORSHIP_LUABIND_H
#define METEORSHIP_LUABIND_H

// How a binding is written: reflection gives Lua what a struct's fields already say, so a
// binding only names what fields don't give.
//
//   // a struct as a Lua type: its public fields in snake_case (sf.Vector2f, a settings part)
//   bind_struct<Data::Audio>(lua, "AudioSettings");
//
//   // what a hook gets: every field read-only, handed out as a copy; a reference or pointer
//   // field (World&) gives the thing itself; MS_LUA_MAYBE entity fields give nil for none
//   bind_view<combat::DamageContext>(lua, "DamageContext")
//       .property("ecs", [](const combat::DamageContext& c) -> engine::ecs::ECS& { return c.world.getECS(); })
//       .method("forward", [](const combat::DamageContext& c) { ... });
//
//   // an options table read into a struct by snake_case field names: an unknown key or a
//   // value of the wrong kind is an error that names the call
//   const auto placement = read_options<ecs::Placement>(options, "spawn_body");
//
//   // a struct (or vector, map, optional...) as a Lua table
//   return to_table(lua, profile.slots[slot]);
//
//   // an entity that may be none, nil in Lua when it is
//   return maybe(world::spawnEnemy(world, id, position));
//
// Field marks (MS_LUA_HIDDEN, MS_LUA_NAME, MS_LUA_WRITABLE, MS_LUA_MAYBE) are in
// engine/Scripting/LuaMarks.h. Components don't come through here: they are bound from
// the component registry (engine/Scripting/LuaComponents.h), with the same marks.
//
// Clang (and so clangd) can't parse reflection yet, so for it the reflection-based parts
// are only declared (the #else blocks); the game is always built by GCC.

#include "engine/Scripting/sol_optional_compat.h"

#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <sol/sol.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Core/Reflection.h"
#include "engine/ECS/ComponentMark.h" // LuaFields
#include "engine/ECS/Entity.h"
#include "engine/Scripting/LuaMarks.h"
#include "engine/Scripting/lua_finalizers.h"

namespace ms::engine::scripting {
    // ---- small things every binding needs ----

    // an entity that may be none, as Lua gets it: nil for NullEntity
    [[nodiscard]] inline std::optional<ecs::Entity> maybe(const ecs::Entity entity) {
        return entity == ecs::NullEntity ? std::nullopt : std::optional(entity);
    }

    // several results, or a single nil when there are none: chunks:group_at(position)
    template<typename... T>
    sol::variadic_results values_or_nil(sol::this_state state, const std::optional<std::tuple<T...>>& values) {
        sol::variadic_results results;
        if (!values) {
            results.push_back(sol::make_object(state, sol::lua_nil));
            return results;
        }
        std::apply([&](const auto&... value) { (results.push_back(sol::make_object(state, value)), ...); }, *values);
        return results;
    }

    // the name Lua uses for a C++ name: snake_case
    inline std::string to_lua_snake_case(const std::string_view name) {
        return core::toSnakeCase(name);
    }

    // ---- a struct as a Lua type ----

    // how bind_struct shows a struct's public fields
    struct LuaStruct {
        LuaFields fields = LuaFields::SnakeCase; // their names; None: no fields at all
        // Lua reads copies and can't set them (a hook's context); MS_LUA_WRITABLE fields
        // can still be set. Otherwise fields are read and written in place, as sol binds
        // members (rect.position.x = 5 changes the rect).
        bool readOnly = false;
    };

    // What bind_struct gives back, to add what the fields don't give. Each call names the
    // Lua key; a key that is also a field replaces the field.
    template<typename T>
    class LuaType {
        sol::usertype<T> type_;

    public:
        explicit LuaType(sol::usertype<T> type) : type_(std::move(type)) {}

        // value:name(...): f(T& or const T&, ...)
        template<typename F>
        LuaType& method(const std::string_view name, F&& f) {
            type_[std::string(name)] = std::forward<F>(f);
            return *this;
        }

        // value.name, read-only: get(const T&)
        template<typename Get>
        LuaType& property(const std::string_view name, Get&& get) {
            type_[std::string(name)] = sol::readonly_property(std::forward<Get>(get));
            return *this;
        }

        // value.name, read and set: get(const T&), set(T&, value)
        template<typename Get, typename Set>
        LuaType& property(const std::string_view name, Get&& get, Set&& set) {
            type_[std::string(name)] = sol::property(std::forward<Get>(get), std::forward<Set>(set));
            return *this;
        }

        // Type.name(...): a function on the type table (it takes no value)
        template<typename F>
        LuaType& function(const std::string_view name, F&& f) {
            type_[std::string(name)] = std::forward<F>(f);
            return *this;
        }

        // the sol usertype, for anything else (meta functions, constructors...); a handle
        // to the same type, so keep it by value
        [[nodiscard]] sol::usertype<T> usertype() const { return type_; }
    };

#if defined(__cpp_impl_reflection)
    namespace detail {
        template<typename T> struct IsOptional : std::false_type {};
        template<typename V> struct IsOptional<std::optional<V>> : std::true_type {};
        template<typename T> struct IsList : std::false_type {};
        template<typename V, typename A> struct IsList<std::vector<V, A>> : std::true_type {};
        template<typename V, std::size_t N> struct IsList<std::array<V, N>> : std::true_type {};
        template<typename T> struct IsStringMap : std::false_type {};
        template<typename V, typename C, typename A>
        struct IsStringMap<std::map<std::string, V, C, A>> : std::true_type {};
        template<typename V, typename H, typename E, typename A>
        struct IsStringMap<std::unordered_map<std::string, V, H, E, A>> : std::true_type {};

        // a public field with a name that no MS_LUA_HIDDEN keeps away
        consteval bool luaVisible(const std::meta::info field) {
            return std::meta::has_identifier(field) && std::meta::is_public(field) && !std::meta::is_bit_field(field) &&
                   !hasMark<LuaHidden>(field);
        }

        template<typename T>
        consteval auto luaFields() {
            return std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        }

        // the field's Lua name: its MS_LUA_NAME, else its C++ name as `how` says
        template<std::meta::info Field>
        std::string luaFieldName(const LuaFields how) {
            constexpr std::string_view marked = markedLuaName(Field);
            constexpr std::string_view name = std::meta::identifier_of(Field);
            if constexpr (!marked.empty()) return std::string(marked);
            else return how == LuaFields::AsWritten ? std::string(name) : core::toSnakeCase(name);
        }

        template<typename T, std::meta::info Field>
        void bindField(sol::usertype<T>& type, const std::string& name, const bool readOnly) {
            using F = typename [:std::meta::type_of(Field):];
            constexpr bool writable = hasMark<LuaWritable>(Field);
            if constexpr (std::is_reference_v<F>) {
                // the thing itself (the world a hook runs in), never a copy
                type[name] = sol::readonly_property([](const T& self) -> F { return self.[:Field:]; });
            } else if constexpr (std::is_pointer_v<F>) {
                type[name] = sol::readonly_property([](const T& self) { return self.[:Field:]; });
            } else if constexpr (hasMark<LuaMaybe>(Field)) {
                static_assert(std::is_same_v<F, ecs::Entity>, "MS_LUA_MAYBE marks an Entity field");
                const auto get = [](const T& self) { return maybe(self.[:Field:]); };
                if (writable || !readOnly) {
                    type[name] = sol::property(get, [](T& self, const std::optional<ecs::Entity> entity) {
                        self.[:Field:] = entity.value_or(ecs::NullEntity);
                    });
                } else {
                    type[name] = sol::readonly_property(get);
                }
            } else if constexpr (std::is_same_v<F, std::uint64_t>) {
                // as Lua's integers hold it: bit for bit
                const auto get = [](const T& self) { return static_cast<std::int64_t>(self.[:Field:]); };
                if (writable || !readOnly) {
                    type[name] = sol::property(get, [](T& self, const std::int64_t value) {
                        self.[:Field:] = static_cast<std::uint64_t>(value);
                    });
                } else {
                    type[name] = sol::readonly_property(get);
                }
            } else if constexpr (std::is_copy_constructible_v<F>) {
                if (!readOnly) {
                    type[name] = &[:Field:];
                } else if (writable) {
                    type[name] = sol::property([](const T& self) { return self.[:Field:]; },
                                               [](T& self, F value) { self.[:Field:] = std::move(value); });
                } else {
                    type[name] = sol::readonly_property([](const T& self) { return self.[:Field:]; });
                }
            }
        }

        template<typename T>
        void bindFields(sol::usertype<T>& type, const LuaStruct how) {
            static constexpr auto fields = luaFields<T>();
            template for (constexpr auto field : fields) {
                if constexpr (luaVisible(field)) bindField<T, field>(type, luaFieldName<field>(how.fields), how.readOnly);
            }
        }

        // ---- options ----

        template<typename F>
        std::string optionExpected() {
            if constexpr (IsOptional<F>::value) return optionExpected<typename F::value_type>();
            else if constexpr (std::is_same_v<F, bool>) return "true or false";
            else if constexpr (std::is_arithmetic_v<F>) return "a number";
            else if constexpr (std::is_enum_v<F>) return "one of " + core::enumNameList<F>();
            else if constexpr (std::is_same_v<F, std::string>) return "a string";
            else if constexpr (std::is_same_v<F, sf::Color>) return "an sf.Color or {r, g, b [, a]}";
            else if constexpr (std::is_same_v<F, sol::protected_function>) return "a function";
            else if constexpr (std::is_same_v<F, sf::Vector2f>) return "an sf.Vector2f";
            else if constexpr (std::is_same_v<F, sol::table>) return "a table";
            else return "a " + std::string(std::meta::display_string_of(^^F));
        }

        // the value as an F; nullopt when it is something else
        template<typename F>
        std::optional<F> readOption(const sol::object& value) {
            const auto type = value.get_type();
            if constexpr (IsOptional<F>::value) {
                if (auto inner = readOption<typename F::value_type>(value)) return F(std::move(*inner));
                return std::nullopt;
            } else if constexpr (std::is_same_v<F, bool>) {
                if (type == sol::type::boolean) return value.as<bool>();
            } else if constexpr (std::is_same_v<F, std::uint64_t>) {
                if (type == sol::type::number) return static_cast<std::uint64_t>(value.as<std::int64_t>());
            } else if constexpr (std::is_arithmetic_v<F>) {
                if (type == sol::type::number) return value.as<F>();
            } else if constexpr (std::is_enum_v<F>) {
                if (type == sol::type::number) return static_cast<F>(value.as<std::underlying_type_t<F>>());
                if (type == sol::type::string) return core::enumFromName<F>(value.as<std::string>());
            } else if constexpr (std::is_same_v<F, std::string>) {
                if (type == sol::type::string) return value.as<std::string>();
            } else if constexpr (std::is_same_v<F, sf::Color>) {
                if (value.is<sf::Color>()) return value.as<sf::Color>();
                if (type == sol::type::table) {
                    const auto table = value.as<sol::table>();
                    const auto channel = [&table](const int index) {
                        return static_cast<std::uint8_t>(std::clamp(table.get_or(index, 255), 0, 255));
                    };
                    return sf::Color(channel(1), channel(2), channel(3), channel(4));
                }
            } else if constexpr (std::is_same_v<F, sol::protected_function>) {
                if (type == sol::type::function) return value.as<sol::protected_function>();
            } else {
                if (value.is<F>()) return value.as<F>();
            }
            return std::nullopt;
        }

        template<typename T>
        std::string optionNames() {
            std::string names;
            static constexpr auto fields = luaFields<T>();
            template for (constexpr auto field : fields) {
                if constexpr (luaVisible(field)) {
                    if (!names.empty()) names += ", ";
                    names += luaFieldName<field>(LuaFields::SnakeCase);
                }
            }
            return names;
        }

        template<typename T>
        void readOptions(const sol::table& options, const std::string_view what, T& values) {
            static constexpr auto fields = luaFields<T>();
            for (const auto& [key, value] : options) {
                if (key.get_type() != sol::type::string) {
                    throw std::runtime_error(std::format("{}: options are named (takes {})", what, optionNames<T>()));
                }
                const auto name = key.as<std::string>();
                bool known = false;
                template for (constexpr auto field : fields) {
                    if constexpr (luaVisible(field)) {
                        if (!known && name == luaFieldName<field>(LuaFields::SnakeCase)) {
                            known = true;
                            using F = typename [:std::meta::type_of(field):];
                            auto read = readOption<F>(value);
                            if (!read) throw std::runtime_error(std::format("{}: '{}' must be {}", what, name, optionExpected<F>()));
                            values.[:field:] = std::move(*read);
                        }
                    }
                }
                if (!known) throw std::runtime_error(std::format("{}: no option '{}' (takes {})", what, name, optionNames<T>()));
            }
        }

        // whether sol has a usertype for T in this state (then T goes to Lua as one)
        template<typename T>
        bool hasUsertype(lua_State* L) {
            const bool found = luaL_getmetatable(L, sol::usertype_traits<T>::metatable().c_str()) != LUA_TNIL;
            lua_pop(L, 1);
            return found;
        }
    }

    template<typename T>
    sol::object to_lua(sol::state_view lua, const T& value) {
        using namespace detail;
        if constexpr (IsOptional<T>::value) {
            return value ? to_lua(lua, *value) : sol::make_object(lua, sol::lua_nil);
        } else if constexpr (std::is_same_v<T, std::uint64_t>) {
            return sol::make_object(lua, static_cast<std::int64_t>(value)); // bit for bit
        } else if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T> || std::is_same_v<T, std::string> ||
                             std::is_same_v<T, std::string_view>) {
            return sol::make_object(lua, value);
        } else if constexpr (IsList<T>::value) {
            auto table = lua.create_table(static_cast<int>(value.size()), 0);
            for (std::size_t i = 0; i < value.size(); ++i) table[i + 1] = to_lua(lua, value[i]);
            return table;
        } else if constexpr (IsStringMap<T>::value) {
            auto table = lua.create_table();
            for (const auto& [key, item] : value) table[key] = to_lua(lua, item);
            return table;
        } else if constexpr (std::is_class_v<T>) {
            // a type Lua knows (sf.Vector2f, a bound struct) as a copy of it; anything else
            // as a table of its fields
            if (hasUsertype<T>(lua.lua_state())) return sol::make_object(lua, value);
            auto table = lua.create_table();
            static constexpr auto fields = luaFields<T>();
            template for (constexpr auto field : fields) {
                if constexpr (luaVisible(field)) {
                    using F = typename [:std::meta::type_of(field):];
                    if constexpr (!std::is_reference_v<F> && !std::is_pointer_v<F>) {
                        const auto name = luaFieldName<field>(LuaFields::SnakeCase);
                        if constexpr (hasMark<LuaMaybe>(field)) table[name] = maybe(value.[:field:]);
                        else table[name] = to_lua(lua, value.[:field:]);
                    }
                }
            }
            return table;
        } else {
            static_assert(!sizeof(T), "to_lua: no way to give this type to Lua");
        }
    }

    template<typename T, typename... Args>
    LuaType<T> bind_struct(sol::state& lua, const std::string_view name, const LuaStruct how = {}, Args&&... args) {
        auto type = lua.new_usertype<T>(std::string(name), std::forward<Args>(args)...);
        drop_noop_finalizer<T>(lua);
        if (how.fields != LuaFields::None) detail::bindFields<T>(type, how);
        return LuaType<T>(std::move(type));
    }

    template<typename T>
    T read_options(const sol::optional<sol::table>& options, const std::string_view what, T values = {}) {
        if (options) detail::readOptions(*options, what, values);
        return values;
    }

    namespace detail {
        consteval bool reflectableMethod(const std::meta::info member) {
            return std::meta::is_function(member) && std::meta::has_identifier(member) && std::meta::is_public(member) &&
                   !std::meta::is_special_member_function(member) && !std::meta::is_function_template(member) &&
                   !std::meta::is_operator_function(member) && !std::meta::is_static_member(member) &&
                   !std::meta::is_deleted(member);
        }

        template<typename Members>
        consteval std::size_t overloadCount(const Members& members, const std::string_view name) {
            std::size_t count = 0;
            for (const auto member : members) {
                if (std::meta::is_function(member) && std::meta::has_identifier(member) &&
                    std::meta::identifier_of(member) == name) {
                    ++count;
                }
            }
            return count;
        }
    }

    // every public method of T with one overload (Lua couldn't tell overloads apart), as
    // value:<snake_case name>(...)
    template<typename T>
    void bind_reflected_methods(sol::usertype<T>& usertype) {
        static constexpr auto members = std::define_static_array(
            std::meta::members_of(^^T, std::meta::access_context::current()));
        template for (constexpr auto member : members) {
            if constexpr (detail::reflectableMethod(member)) {
                constexpr auto name = std::meta::identifier_of(member);
                if constexpr (detail::overloadCount(members, name) == 1) usertype[core::toSnakeCase(name)] = &[:member:];
            }
        }
    }

    // the enum as a read-only Lua table of its enumerators, by their C++ names
    template<typename Enum>
    sol::table bind_reflected_enum(sol::state& lua, const std::string_view name) {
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
    template<typename T>
    sol::object to_lua(sol::state_view lua, const T& value);
    template<typename T, typename... Args>
    LuaType<T> bind_struct(sol::state& lua, std::string_view name, LuaStruct how = {}, Args&&... args);
    template<typename T>
    T read_options(const sol::optional<sol::table>& options, std::string_view what, T values = {});
    template<typename T>
    void bind_reflected_methods(sol::usertype<T>& usertype);
    template<typename Enum>
    sol::table bind_reflected_enum(sol::state& lua, std::string_view name);
#endif

    // a struct (or list, map...) as a Lua table; see to_lua
    template<typename T>
    sol::table to_table(sol::state_view lua, const T& value) {
        return to_lua(lua, value).template as<sol::table>();
    }

    // what a hook gets: every field read-only, as copies (MS_LUA_WRITABLE ones may be set)
    template<typename T>
    LuaType<T> bind_view(sol::state& lua, const std::string_view name) {
        return bind_struct<T>(lua, name, {.readOnly = true}, sol::no_constructor);
    }

    // an event type as <Name>Event, its fields in snake_case, also found as events.<Name>
    template<typename T>
    LuaType<T> bind_reflected_event(sol::state& lua, sol::table& events) {
        const std::string eventName(core::typeIdentifier<T>());
        const std::string typeName = eventName + "Event";
        auto type = bind_struct<T>(lua, typeName, {}, sol::no_constructor);
        events[eventName] = lua.get<sol::object>(typeName);
        return type;
    }

    template<typename... Events>
    void bind_reflected_events(sol::state& lua, sol::table& events) {
        (bind_reflected_event<Events>(lua, events), ...);
    }
}

#endif // METEORSHIP_LUABIND_H
