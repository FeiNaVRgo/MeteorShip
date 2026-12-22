#ifndef METEORSHIP_TRAITSTATE_H
#define METEORSHIP_TRAITSTATE_H

// The table a trait's script keeps things in (context.trait.state), apart from Ship/Traits.h so
// that not everything that asks for a stat needs sol.

#include <utility>

#include <boost/json.hpp>
#include <sol/sol.hpp>

#include "engine/Scripting/LuaJson.h"

namespace ms::ship {
    struct TraitState {
        // what a saved run had in it, until a script first asks for the table
        boost::json::value saved;
        sol::table table;

        [[nodiscard]] sol::table& in(const sol::state_view lua) {
            if (!table.valid()) {
                const sol::object loaded = engine::scripting::toLua(lua, std::exchange(saved, nullptr));
                table = loaded.get_type() == sol::type::table ? loaded.as<sol::table>() : sol::state_view(lua).create_table();
            }
            return table;
        }
    };
}

#endif //METEORSHIP_TRAITSTATE_H
