#ifndef METEORSHIP_LUA_JSON_H
#define METEORSHIP_LUA_JSON_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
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

    // The other way: a Lua value as JSON, so data written as a Lua table can be read like
    // a definition file. A table with only the keys 1..n is an array (an empty one too),
    // any other an object, whose keys must be strings; whole numbers become integers.
    // Throws std::runtime_error naming `where` for what JSON can't hold (a function).
    inline boost::json::value toJson(const sol::object& value, const std::string& where) {
        switch (value.get_type()) {
            case sol::type::lua_nil: return nullptr;
            case sol::type::boolean: return value.as<bool>();
            case sol::type::number: {
                const double number = value.as<double>();
                if (std::floor(number) == number && std::abs(number) < 9.0e15) return static_cast<std::int64_t>(number);
                return number;
            }
            case sol::type::string: return boost::json::string(value.as<std::string>());
            case sol::type::table: {
                const sol::table table = value.as<sol::table>();
                std::size_t count = 0;
                bool sequence = true;
                for (const auto& [key, item] : table) {
                    ++count;
                    if (key.get_type() != sol::type::number) sequence = false;
                }
                // the keys 1..n, each once
                for (std::size_t index = 1; sequence && index <= count; ++index) {
                    if (table[index].get_type() == sol::type::lua_nil) sequence = false;
                }
                if (sequence) {
                    boost::json::array array;
                    for (std::size_t index = 1; index <= count; ++index) {
                        array.push_back(toJson(table[index].get<sol::object>(), where));
                    }
                    return array;
                }
                boost::json::object object;
                for (const auto& [key, item] : table) {
                    if (key.get_type() != sol::type::string) {
                        throw std::runtime_error(where + ": a table mixes names with numbered entries");
                    }
                    object[key.as<std::string>()] = toJson(item, where + "." + key.as<std::string>());
                }
                return object;
            }
            default: throw std::runtime_error(where + ": only numbers, strings, booleans and tables can be read as data");
        }
    }
}

#endif //METEORSHIP_LUA_JSON_H
