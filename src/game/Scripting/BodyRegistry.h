#ifndef METEORSHIP_BODYREGISTRY_H
#define METEORSHIP_BODYREGISTRY_H

// The Lua table body kinds are defined in (CUSTOM_ENTITIES.md, Bodies):
//
//   bodies.define("asteroid", { radius = 36, make = function(body) ... end })
//
// It lives in Lua, like effects.on's listeners, so a script can define a kind anywhere
// (scripts/lua/bodies/*.lua all run when a run starts) and F5 simply defines it again.
// The game reads it in Scripting/Bodies.cpp. Kept apart so the tests can set it up.

#include <sol/sol.hpp>

namespace ms::scripting {
    // Makes the global `bodies` table, unless a script state already has one.
    inline void installBodyRegistry(sol::state_view lua) {
        lua.script(R"lua(
            if bodies then return end
            bodies = { kinds = {} }
            -- bodies.define(id, kind) -> kind. kind.make(body) builds it (required);
            -- radius, keep_whole, effects and on_death are optional
            function bodies.define(id, kind)
                if type(id) ~= "string" or id == "" then
                    error("bodies.define: the first argument must be the kind's name", 2)
                end
                local function wrong(what) error("bodies.define('" .. id .. "'): " .. what, 3) end
                if type(kind) ~= "table" then wrong("the second argument must be a table") end
                if type(kind.make) ~= "function" then wrong("'make' must be a function(body)") end
                if kind.radius ~= nil and (type(kind.radius) ~= "number" or kind.radius <= 0) then
                    wrong("'radius' must be a number above 0")
                end
                if kind.on_death ~= nil and type(kind.on_death) ~= "function" then
                    wrong("'on_death' must be a function(body)")
                end
                if kind.effects ~= nil and type(kind.effects) ~= "table" then
                    wrong("'effects' must be a table of actions")
                end
                kind.id = id
                kind._effects = nil -- read again from `effects` the next time one is made
                bodies.kinds[id] = kind
                return kind
            end
        )lua");
    }
}

#endif //METEORSHIP_BODYREGISTRY_H
