// lua_steam_bind: see lua_steam_bindings.h
#include "game/LuaBindings/lua_steam_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <optional>
#include <string>

#include <sol/sol.hpp>

#include "engine/Platform/Steam.h"
#include "game/Scripting/AchievementRegistry.h"

namespace ms::scripting {
    void lua_steam_bind(sol::state& lua, engine::platform::Steam& steam) {
        installAchievementRegistry(lua);
        auto table = lua.create_named_table("steam");
        // whether the game runs with Steam; everything below does nothing (false, nil) without
        table["available"] = [&steam] { return steam.available(); };
        table["user_name"] = [&steam] { return steam.userName(); };
        table["status"] = [&steam] { return steam.status(); };
        // achievements, by their API names on the Steamworks site
        table["unlock"] = [&steam](const std::string& name) { return steam.unlockAchievement(name); };
        table["has_achievement"] = [&steam](const std::string& name) { return steam.hasAchievement(name); };
        table["clear_achievement"] = [&steam](const std::string& name) { return steam.clearAchievement(name); };
        // steam.progress(name, current, most): Steam's "3 / 10" notice
        table["progress"] = [&steam](const std::string& name, const int current, const int most) {
            return steam.showProgress(name, current, most);
        };
        // stats (whole numbers), by their API names
        table["set_stat"] = [&steam](const std::string& name, const int value) { return steam.setStat(name, value); };
        table["get_stat"] = [&steam](const std::string& name) -> std::optional<int> { return steam.getStat(name); };
        table["add_stat"] = [&steam](const std::string& name, const sol::optional<int> amount) {
            const auto now = steam.getStat(name);
            return now && steam.setStat(name, *now + amount.value_or(1));
        };
        // rich presence: steam.presence("status", "Wave 7") (nil or "" clears that key)
        table["presence"] = [&steam](const std::string& key, const sol::optional<std::string> value) {
            return steam.setPresence(key, value.value_or(std::string()));
        };
        table["clear_presence"] = [&steam] { steam.clearPresence(); };
        // stats and achievements go to Steam every few seconds by themselves; this sends them now
        table["store"] = [&steam] { steam.storeStats(); };
    }
}
