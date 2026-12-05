#ifndef METEORSHIP_LUA_JSON_H
#define METEORSHIP_LUA_JSON_H

#include <cstddef>
#include <string>

#include <boost/json.hpp>
#include <sol/sol.hpp>

namespace ms::engine::scripting {
    // A JSON value as the Lua value it reads as: objects and arrays become tables
    // (arrays from index 1), null becomes nil.
    inline sol::object toLua(sol::state_view lua, const boost::json::value& value) {
        switch (value.kind()) {
            case boost::json::kind::null: return sol::make_object(lua, sol::lua_nil);
            case boost::json::kind::bool_: return sol::make_object(lua, value.as_bool());
            case boost::json::kind::int64: return sol::make_object(lua, value.as_int64());
            case boost::json::kind::uint64: return sol::make_object(lua, value.as_uint64());
            case boost::json::kind::double_: return sol::make_object(lua, value.as_double());
            case boost::json::kind::string: return sol::make_object(lua, std::string(value.as_string()));
            case boost::json::kind::array: {
                sol::table table = lua.create_table();
                const auto& array = value.as_array();
                for (std::size_t index = 0; index < array.size(); ++index) table[index + 1] = toLua(lua, array[index]);
                return sol::make_object(lua, table);
            }
            case boost::json::kind::object: {
                sol::table table = lua.create_table();
                for (const auto& [key, child] : value.as_object()) table[std::string(key)] = toLua(lua, child);
                return sol::make_object(lua, table);
            }
        }
        return sol::make_object(lua, sol::lua_nil);
    }
}

#endif //METEORSHIP_LUA_JSON_H
