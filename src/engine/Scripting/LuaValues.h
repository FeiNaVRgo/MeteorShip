#ifndef METEORSHIP_LUAVALUES_H
#define METEORSHIP_LUAVALUES_H

// How a component field's value crosses into Lua and back when all the code has is its
// type_info and an address (engine/Scripting/LuaComponents.h). Numbers, bool, strings
// and the SFML value types are known; any other value type a component holds needs
// one lua_value_type<T>() where its Lua usertype is made:
//
//   lua.new_usertype<inventory::SpellFormation>(...);
//   engine::scripting::lua_value_type<inventory::SpellFormation>();
//
// A field whose type has none is left out of Lua (and named in the log when the
// components are bound). Values always cross as copies: nothing Lua keeps points into a
// pool (ECS audit, ECS6).

#include "engine/Scripting/sol_optional_compat.h"

#include <stdexcept>
#include <string>
#include <string_view>
#include <typeindex>
#include <typeinfo>
#include <optional>
#include <unordered_map>

#include <sol/sol.hpp>

#include "engine/ECS/ComponentInfo.h"

namespace ms::engine::scripting {
    struct LuaValue {
        std::string_view name;                                // for messages
        void (*push)(lua_State* L, const void* value) = nullptr;
        // writes the Lua value at `index` into `value`; false when it isn't one of these
        bool (*assign)(lua_State* L, int index, void* value) = nullptr;
        ecs::ValueOps ops;
    };

    class LuaValues {
        std::unordered_map<std::type_index, LuaValue> known;

    public:
        static LuaValues& instance();

        void add(const std::type_info& type, const LuaValue& value) { known.insert_or_assign(type, value); }

        [[nodiscard]] const LuaValue* find(const std::type_info& type) const {
            const auto found = known.find(type);
            return found == known.end() ? nullptr : &found->second;
        }
    };

    // T as its sol usertype (or whatever sol makes of it), copied both ways
    template<typename T>
    LuaValue sol_lua_value() {
        return LuaValue{
            .name = ecs::componentTypeName<T>(),
            .push = [](lua_State* L, const void* value) { sol::stack::push(L, T(*static_cast<const T*>(value))); },
            .assign = [](lua_State* L, const int index, void* value) {
                auto given = sol::stack::check_get<T>(L, index);
                if (!given) return false;
                *static_cast<T*>(value) = *given;
                return true;
            },
            .ops = ecs::valueOps<T>(),
        };
    }

    // lets component fields (and reflected methods) of type T cross into Lua
    template<typename T>
    void lua_value_type() {
        LuaValues::instance().add(typeid(T), sol_lua_value<T>());
    }

    // A described field (engine/Core/FieldInfo.h), ready to read into Lua and write back
    // from it: a component's field, an event's.
    struct LuaFieldAccess {
        std::size_t offset = 0;
        const LuaValue* value = nullptr; // nullptr: an enum, read as an integer
        std::size_t enumSize = 0;
        bool enumSigned = false;
        bool maybe = false;              // an Entity that is nil in Lua when it is NullEntity
    };

    // nullopt when Lua has no way to hold the field's type (no LuaValue for it)
    [[nodiscard]] std::optional<LuaFieldAccess> lua_field_access(const core::FieldInfo& field);
    // pushes the field of `object`
    void push_field(lua_State* L, const LuaFieldAccess& field, const void* object);
    // writes the Lua value at `index` into the field of `object`; false when it is the wrong kind
    [[nodiscard]] bool assign_field(lua_State* L, const LuaFieldAccess& field, void* object, int index);
}

#endif // METEORSHIP_LUAVALUES_H
