#ifndef METEORSHIP_PILOTREGISTRY_H
#define METEORSHIP_PILOTREGISTRY_H

// The Lua table pilots are defined in (CUSTOM_ENTITIES.md, Pilots):
//
//   pilots.define("vex", { name = "Vex", ship = "interceptor", stats = { speed = 1.2 }, ... })
//
// Like bodies, it lives in Lua: scripts/lua/pilots/*.lua all run when the game starts,
// and F5 simply defines them again. pilots.order keeps the pilots in the order they were
// first defined (files in name order), which is the order the pilot select screen shows.
// The game reads it in Pilots/Pilots.cpp. Kept apart so the tests can set it up.

#include <sol/sol.hpp>

#include "game/Inventory/ItemKind.h"
#include "game/Lua/TraitHooks.h"
#include "game/Ship/ShipStats.h"

namespace ms::pilots {
    // Makes the global `pilots` table, unless a script state already has one.
    inline void installPilotRegistry(sol::state_view lua) {
        // what a loadout may list: "spells", "turrets"...
        auto kits = lua.create_table();
        for (const auto kind : inventory::AllItemKinds) kits.add(inventory::pluralOf(kind));
        auto stats = lua.create_table();
        for (const auto& stat : ship::ShipStatList) stats.add(stat.name);
        // what runs on something happening, every game event's on_<name> among them
        auto hooks = lua.create_table();
        hooks.add("on_start");
        for (const auto& name : ms::lua::traitHookNames()) {
            if (name != "on_gain") hooks.add(name); // a pilot's is on_start
        }
        const sol::protected_function install = lua.load(R"lua(
            local KIT_NAMES, STAT_NAMES, HOOK_NAMES = ...
            if pilots then return end
            pilots = { kinds = {}, order = {} }

            local function set(names)
                local result = {}
                for _, name in ipairs(names) do result[name] = true end
                return result
            end
            local KITS, STATS, HOOKS = set(KIT_NAMES), set(STAT_NAMES), set(HOOK_NAMES)
            local TEXTS = { "name", "description", "ship", "portrait", "locked" }

            -- pilots.define(id, pilot) -> pilot. Everything but the id is optional.
            function pilots.define(id, pilot)
                if type(id) ~= "string" or id == "" then
                    error("pilots.define: the first argument must be the pilot's id", 2)
                end
                local function wrong(what) error("pilots.define('" .. id .. "'): " .. what, 3) end
                if type(pilot) ~= "table" then wrong("the second argument must be a table") end
                for _, key in ipairs(TEXTS) do
                    if pilot[key] ~= nil and type(pilot[key]) ~= "string" then wrong("'" .. key .. "' must be a string") end
                end
                for key, value in pairs(pilot) do
                    local hook = type(key) == "string" and key:sub(1, 3) == "on_"
                    if hook and not HOOKS[key] then wrong("there is no hook '" .. key .. "' (CUSTOM_ENTITIES.md, Pilots)") end
                    if (hook or key == "controller") and type(value) ~= "function" then wrong("'" .. key .. "' must be a function") end
                end
                if pilot.stats ~= nil then
                    if type(pilot.stats) ~= "table" then wrong("'stats' must be a table") end
                    for key, value in pairs(pilot.stats) do
                        if not STATS[key] then
                            wrong("'stats' has no '" .. tostring(key) .. "' (" .. table.concat(STAT_NAMES, ", ") .. ")")
                        end
                        if type(value) ~= "number" or value < 0 then wrong("stat '" .. key .. "' must be a number, 0 or more") end
                    end
                end
                if pilot.abilities ~= nil then
                    if type(pilot.abilities) ~= "table" then wrong("'abilities' must be a list") end
                    for index, ability in ipairs(pilot.abilities) do
                        local where = "ability " .. index
                        if type(ability) ~= "table" then wrong(where .. " must be a table") end
                        if type(ability.name) ~= "string" or ability.name == "" then wrong(where .. " needs a 'name'") end
                        where = "ability '" .. ability.name .. "'"
                        if type(ability.use) ~= "function" then wrong(where .. ": 'use' must be a function(context)") end
                        if ability.on_end ~= nil and type(ability.on_end) ~= "function" then
                            wrong(where .. ": 'on_end' must be a function(context)")
                        end
                        if ability.key ~= nil and type(ability.key) ~= "string" and type(ability.key) ~= "number" then
                            wrong(where .. ": 'key' must be a key or mouse button name (\"LShift\", \"MouseRight\") or sf.Keyboard.Key.<name>")
                        end
                        for _, key in ipairs({ "cooldown", "duration" }) do
                            if ability[key] ~= nil and (type(ability[key]) ~= "number" or ability[key] < 0) then
                                wrong(where .. ": '" .. key .. "' must be a number, 0 or more")
                            end
                        end
                    end
                end
                if pilot.loadout ~= nil then
                    if type(pilot.loadout) ~= "table" then wrong("'loadout' must be a table") end
                    for key, list in pairs(pilot.loadout) do
                        if not KITS[key] then
                            wrong("'loadout' has no '" .. tostring(key) .. "' (" .. table.concat(KIT_NAMES, ", ") .. ")")
                        end
                        if type(list) ~= "table" then wrong("loadout '" .. key .. "' must be a list of ids") end
                        for _, item in ipairs(list) do
                            if type(item) ~= "string" then wrong("loadout '" .. key .. "' must be a list of ids") end
                        end
                    end
                end
                pilot.id = id
                if pilots.kinds[id] == nil then table.insert(pilots.order, id) end
                pilots.kinds[id] = pilot
                return pilot
            end
        )lua");
        const auto result = install(kits, stats, hooks);
        if (!result.valid()) throw sol::error(result);
    }
}

#endif //METEORSHIP_PILOTREGISTRY_H
