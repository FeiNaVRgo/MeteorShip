// the Abilities' Lua helper (named in its mark, Abilities.h)
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Scripting/LuaComponent.h"
#include "game/Ship/Abilities.h"

namespace ms::ship {
    namespace {
        Ability& named(Abilities& abilities, const std::string& name) {
            auto* ability = abilities.find(name);
            if (!ability) throw std::runtime_error("the ship has no ability '" + name + "'");
            return *ability;
        }
    }
}

namespace ms::ship {
    // Found by name, and never handed out by reference: abilities:remaining("Blink")
    void lua_abilities_helpers(engine::scripting::LuaComponent& type) {
        type.method("names", [](const Abilities& abilities) {
            std::vector<std::string> names;
            for (const auto& ability : abilities.list) names.push_back(ability.name);
            return sol::as_table(names);
        });
        type.method("has", [](const Abilities& abilities, const std::string& name) { return abilities.find(name) != nullptr; });
        type.method("is_ready", [](Abilities& abilities, const std::string& name) {
            const auto& ability = named(abilities, name);
            return ability.ready() && ability.active == 0.f;
        });
        // seconds until it can be used again
        type.method("remaining", [](Abilities& abilities, const std::string& name) { return named(abilities, name).remaining; });
        type.method("set_remaining", [](Abilities& abilities, const std::string& name, const float seconds) {
            named(abilities, name).remaining = std::max(0.f, seconds);
        });
        type.method("cooldown", [](Abilities& abilities, const std::string& name) { return named(abilities, name).cooldown; });
        type.method("set_cooldown", [](Abilities& abilities, const std::string& name, const float seconds) {
            named(abilities, name).cooldown = std::max(0.f, seconds);
        });
        // seconds until its on_end; 0 while it isn't running
        type.method("active", [](Abilities& abilities, const std::string& name) { return named(abilities, name).active; });
    }
}
