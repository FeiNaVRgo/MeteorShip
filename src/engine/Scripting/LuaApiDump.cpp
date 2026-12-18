#include "engine/Scripting/LuaApiDump.h"

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "engine/ECS/ComponentInfo.h"

namespace ms::engine::scripting {
    namespace {
        // what the base libraries put in _G, left out of the dump
        const std::set<std::string_view> standard{
            "_G",       "_VERSION", "assert", "collectgarbage", "dofile",  "error",    "getmetatable",
            "ipairs",   "load",     "loadfile", "next",         "pairs",   "pcall",    "print",
            "rawequal", "rawget",   "rawlen",   "rawset",       "select",  "setmetatable", "tonumber",
            "tostring", "type",     "xpcall",   "warn",         "math",    "string",   "table",
            "utf8",     "coroutine", "require", "package"};

        // sol keeps each usertype's storage in _G under "sol.<C++ type>.♻" (usertype_traits::gc_table)
        constexpr std::string_view StoragePrefix = "sol.";
        constexpr std::string_view StorageSuffix = ".\xE2\x99\xBB";

        // a key as text, without converting it in place (that would confuse lua_next)
        std::string keyText(lua_State* L, int index) {
            index = lua_absindex(L, index);
            switch (lua_type(L, index)) {
                case LUA_TSTRING: return lua_tostring(L, index);
                case LUA_TNUMBER: {
                    lua_pushvalue(L, index);
                    std::string text = "[" + std::string(lua_tostring(L, -1)) + "]";
                    lua_pop(L, 1);
                    return text;
                }
                case LUA_TBOOLEAN: return lua_toboolean(L, index) ? "[true]" : "[false]";
                default: return std::string("[") + luaL_typename(L, index) + "]";
            }
        }

        // the table at `index` and, when its metatable's __index is a table (a sol enum,
        // a usertype's type table), that one too: "name type" lines under `path`. `open`
        // holds the tables being walked above it, so a cycle stops (whatever order lua_next
        // takes, the same text comes out).
        void describeTable(lua_State* L, const int index, const std::string& path, const int depth,
                           std::vector<std::string>& lines, std::set<const void*>& open) {
            const int table = lua_absindex(L, index);
            if (!open.insert(lua_topointer(L, table)).second) {
                lines.push_back(path + " (cycle)");
                return;
            }
            const auto walk = [&](const int at, const char* via) {
                lua_pushnil(L);
                while (lua_next(L, at) != 0) {
                    const std::string key = keyText(L, -2);
                    if (!key.starts_with("__") && !key.starts_with("sol.")) {
                        const std::string name = path + "." + key;
                        const int type = lua_type(L, -1);
                        lines.push_back(name + " " + luaL_typename(L, -1) + via);
                        if (type == LUA_TTABLE && depth < 3) describeTable(L, -1, name, depth + 1, lines, open);
                    }
                    lua_pop(L, 1);
                }
            };
            walk(table, "");
            if (lua_getmetatable(L, table)) {
                lua_getfield(L, -1, "__index");
                if (lua_type(L, -1) == LUA_TTABLE && lua_topointer(L, -1) != lua_topointer(L, table)) {
                    walk(lua_gettop(L), " (index)");
                }
                lua_pop(L, 2);
            }
            open.erase(lua_topointer(L, table));
        }
    }

    std::string describeLuaApi(sol::state_view lua) {
        lua_State* L = lua.lua_state();
        std::vector<std::string> lines;
        std::set<const void*> open;

        lua_pushglobaltable(L);
        const int globals = lua_gettop(L);
        open.insert(lua_topointer(L, globals));
        std::vector<std::string> storageKeys;
        lua_pushnil(L);
        while (lua_next(L, globals) != 0) {
            const std::string key = keyText(L, -2);
            if (key.starts_with(StoragePrefix)) {
                if (key.ends_with(StorageSuffix)) storageKeys.push_back(key);
            } else if (!standard.contains(key)) {
                lines.push_back(key + " " + luaL_typename(L, -1));
                if (lua_type(L, -1) == LUA_TTABLE) describeTable(L, -1, key, 1, lines, open);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);

        // every usertype's members by name, fields and properties included
        for (const auto& key : storageKeys) {
            const std::string_view type(key.data() + StoragePrefix.size(),
                                        key.size() - StoragePrefix.size() - StorageSuffix.size());
            const auto& storage = sol::u_detail::get_usertype_storage_base(L, key.c_str());
            lines.push_back("usertype " + std::string(type));
            for (const auto& [name, call] : storage.string_keys) {
                (void)call;
                lines.push_back("usertype " + std::string(type) + " :" + std::string(name));
            }
        }

        // every component, as the generic bindings make it (LuaComponents.h)
        for (const auto& info : ecs::ComponentRegistry::instance().components()) {
            const std::string prefix = "component " + info->luaName + " (" + info->luaType + ")";
            lines.push_back(prefix);
            for (const auto& field : info->fields) {
                if (!field.hidden) lines.push_back(prefix + " ." + field.luaName);
            }
            for (const auto& method : info->methods) lines.push_back(prefix + " :" + method.luaName);
        }

        std::ranges::sort(lines);
        std::string text;
        for (const auto& line : lines) text += line + "\n";
        return text;
    }
}
