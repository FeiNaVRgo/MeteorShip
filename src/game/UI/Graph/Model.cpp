#include "game/UI/Graph/Model.h"

#include <algorithm>
#include <cstdio>
#include <format>

#include <lua.hpp>

namespace ms::ui::graph {
    namespace {
        // a key of all digits is a list index ("lines.1.label")
        void pushKey(lua_State* lua, const std::string& key) {
            if (!key.empty() && key.size() < 16 && std::ranges::all_of(key, [](const char c) { return c >= '0' && c <= '9'; })) {
                lua_pushinteger(lua, static_cast<lua_Integer>(std::stoll(key)));
            } else {
                lua_pushlstring(lua, key.data(), key.size());
            }
        }
    }

    Scope::Scope(lua_State* lua, const int model) : lua(lua), tables{model} {}

    void Scope::enter(const int item) { tables.push_back(item); }

    void Scope::leave() {
        if (tables.size() > 1) tables.pop_back();
    }

    void Scope::push(const Path& path) const {
        lua_checkstack(lua, 4);
        if (path.keys.empty()) {
            lua_pushnil(lua);
            return;
        }
        bool found = false;
        for (auto table = tables.rbegin(); table != tables.rend(); ++table) {
            pushKey(lua, path.keys.front());
            lua_rawget(lua, *table);
            if (!lua_isnil(lua, -1)) {
                found = true;
                break;
            }
            lua_pop(lua, 1);
        }
        if (!found) {
            lua_pushnil(lua);
            return;
        }
        for (std::size_t i = 1; i < path.keys.size(); ++i) {
            if (lua_type(lua, -1) != LUA_TTABLE) {
                lua_pop(lua, 1);
                lua_pushnil(lua);
                return;
            }
            pushKey(lua, path.keys[i]);
            lua_rawget(lua, -2);
            lua_remove(lua, -2);
        }
    }

    bool Scope::truthy(const Path& path) const {
        push(path);
        const bool value = lua_toboolean(lua, -1) != 0;
        lua_pop(lua, 1);
        return path.negated ? !value : value;
    }

    double Scope::number(const Path& path, const double fallback) const {
        push(path);
        int isNumber = 0;
        const double value = lua_tonumberx(lua, -1, &isNumber);
        lua_pop(lua, 1);
        return isNumber ? value : fallback;
    }

    std::string Scope::text(const Template& words) const {
        std::string result;
        for (const auto& part : words.parts) {
            result += part.literal;
            if (!part.path) continue;
            push(*part.path);
            result += toText(lua, -1);
            lua_pop(lua, 1);
        }
        return result;
    }

    std::vector<std::string> Scope::texts(const Path& path) const {
        std::vector<std::string> result;
        push(path);
        if (lua_type(lua, -1) == LUA_TTABLE) {
            const auto count = static_cast<lua_Integer>(lua_rawlen(lua, -1));
            for (lua_Integer index = 1; index <= count; ++index) {
                lua_rawgeti(lua, -1, index);
                result.push_back(toText(lua, -1));
                lua_pop(lua, 1);
            }
        }
        lua_pop(lua, 1);
        return result;
    }

    std::string toText(lua_State* lua, const int index) {
        switch (lua_type(lua, index)) {
            case LUA_TNIL: return {};
            case LUA_TBOOLEAN: return lua_toboolean(lua, index) ? "true" : "false";
            case LUA_TNUMBER: {
                if (lua_isinteger(lua, index)) return std::to_string(lua_tointeger(lua, index));
                char buffer[32];
                std::snprintf(buffer, sizeof buffer, "%.14g", static_cast<double>(lua_tonumber(lua, index)));
                return buffer;
            }
            case LUA_TSTRING: {
                std::size_t length = 0;
                const char* text = lua_tolstring(lua, index, &length);
                return {text, length};
            }
            default: return std::format("[{}]", lua_typename(lua, lua_type(lua, index)));
        }
    }

    // ---- TableWriter ----

    TableWriter::~TableWriter() {
        if (owns) lua_settop(lua, slot - 1);
    }

    void TableWriter::pushKey(const std::string_view key) const { lua_pushlstring(lua, key.data(), key.size()); }

    void TableWriter::number(const std::string_view key, const double value) const {
        pushKey(key);
        lua_pushnumber(lua, value);
        lua_rawset(lua, slot);
    }

    void TableWriter::integer(const std::string_view key, const long long value) const {
        pushKey(key);
        lua_pushinteger(lua, static_cast<lua_Integer>(value));
        lua_rawset(lua, slot);
    }

    void TableWriter::boolean(const std::string_view key, const bool value) const {
        pushKey(key);
        lua_pushboolean(lua, value ? 1 : 0);
        lua_rawset(lua, slot);
    }

    void TableWriter::text(const std::string_view key, const std::string_view value) const {
        pushKey(key);
        lua_pushlstring(lua, value.data(), value.size());
        lua_rawset(lua, slot);
    }

    void TableWriter::clear(const std::string_view key) const {
        pushKey(key);
        lua_pushnil(lua);
        lua_rawset(lua, slot);
    }

    void TableWriter::handle(const std::string_view key, const int value) const {
        if (value > 0) integer(key, value);
        else clear(key);
    }

    TableWriter TableWriter::table(const std::string_view key) const {
        lua_checkstack(lua, 4);
        pushKey(key);
        lua_rawget(lua, slot);
        if (lua_type(lua, -1) != LUA_TTABLE) {
            lua_pop(lua, 1);
            lua_newtable(lua);
            pushKey(key);
            lua_pushvalue(lua, -2);
            lua_rawset(lua, slot);
        }
        return {lua, lua_gettop(lua), true};
    }

    TableWriter TableWriter::item(const int index) const {
        lua_checkstack(lua, 4);
        lua_rawgeti(lua, slot, index);
        if (lua_type(lua, -1) != LUA_TTABLE) {
            lua_pop(lua, 1);
            lua_newtable(lua);
            lua_pushvalue(lua, -1);
            lua_rawseti(lua, slot, index);
        }
        return {lua, lua_gettop(lua), true};
    }

    void TableWriter::resize(const int count) const {
        for (auto index = static_cast<lua_Integer>(count) + 1;; ++index) {
            lua_rawgeti(lua, slot, index);
            const bool there = !lua_isnil(lua, -1);
            lua_pop(lua, 1);
            if (!there) break;
            lua_pushnil(lua);
            lua_rawseti(lua, slot, index);
        }
    }
}
