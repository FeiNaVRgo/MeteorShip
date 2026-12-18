#ifndef METEORSHIP_FIELDINFO_H
#define METEORSHIP_FIELDINFO_H

// A struct's public fields as code without the C++ type can use them: where each one is,
// what type it has, what Lua calls it. Made by reflection (describeFields<T>), for a
// marked component (engine/ECS/ComponentInfo.h) and a marked event (engine/Events/Event.h);
// the field marks (engine/Scripting/LuaMarks.h) say how Lua names them. MS_LUA_HIDDEN
// fields are described too (C++ code reads them: an event's effects table), marked
// `hidden`; Lua leaves them out.

#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <vector>

#include "engine/Core/Reflection.h"
#include "engine/Scripting/LuaMarks.h"

namespace ms::engine::core {
    struct FieldInfo {
        std::string_view name;           // as written in C++
        std::string luaName;             // its MS_LUA_NAME, else as LuaFields says
        std::size_t offset = 0;
        const std::type_info* type = nullptr;
        std::string_view typeName;       // for messages: "sf::Vector2<float>"
        std::size_t enumSize = 0;        // an enum: the size of its underlying integer (0: not an enum)
        bool enumSigned = false;
        bool maybe = false;              // MS_LUA_MAYBE: an Entity that is nil in Lua when it is NullEntity
        bool hidden = false;             // MS_LUA_HIDDEN: Lua doesn't see it
    };

#if defined(__cpp_impl_reflection)
    // a public field with a name, not a bit field, and not MS_LUA_HIDDEN
    consteval bool isVisibleField(const std::meta::info field) {
        return std::meta::has_identifier(field) && std::meta::is_public(field) && !std::meta::is_bit_field(field) &&
               !scripting::hasMark<scripting::LuaHidden>(field);
    }

    // the field's Lua name: its MS_LUA_NAME, else its C++ name as `how` says
    template<std::meta::info Field>
    std::string fieldLuaName(const scripting::LuaFields how) {
        constexpr std::string_view marked = scripting::markedLuaName(Field);
        constexpr std::string_view name = std::meta::identifier_of(Field);
        if constexpr (!marked.empty()) return std::string(marked);
        else return how == scripting::LuaFields::AsWritten ? std::string(name) : toSnakeCase(name);
    }

    // a public field with a name that isn't a bit field: one describeFields describes
    consteval bool isDescribedField(const std::meta::info field) {
        return std::meta::has_identifier(field) && std::meta::is_public(field) && !std::meta::is_bit_field(field);
    }

    // every public field of T (no base classes), in declaration order, the hidden ones too
    template<typename T>
    std::vector<FieldInfo> describeFields(const scripting::LuaFields how) {
        std::vector<FieldInfo> described;
        static constexpr auto fields = std::define_static_array(
            std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));
        template for (constexpr auto field : fields) {
            if constexpr (isDescribedField(field)) {
                using Field = typename [:std::meta::type_of(field):];
                FieldInfo info{
                    .name = std::meta::identifier_of(field),
                    .luaName = fieldLuaName<field>(how),
                    .offset = std::meta::offset_of(field).bytes,
                    .type = &typeid(Field),
                    .typeName = std::meta::display_string_of(std::meta::type_of(field)),
                    .maybe = scripting::hasMark<scripting::LuaMaybe>(field),
                    .hidden = scripting::hasMark<scripting::LuaHidden>(field),
                };
                if constexpr (std::is_enum_v<Field>) {
                    info.enumSize = sizeof(Field);
                    info.enumSigned = std::is_signed_v<std::underlying_type_t<Field>>;
                }
                described.push_back(std::move(info));
            }
        }
        return described;
    }
#else
    // clangd only: no fields
    template<typename T>
    std::vector<FieldInfo> describeFields(scripting::LuaFields) {
        return {};
    }
#endif
}

#endif //METEORSHIP_FIELDINFO_H
