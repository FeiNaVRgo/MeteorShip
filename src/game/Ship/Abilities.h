#ifndef METEORSHIP_ABILITIES_H
#define METEORSHIP_ABILITIES_H

// A pilot's abilities, each on a key of its own (AbilitySystem): pressing the key (the
// player's control for its place, or one its pilot names) uses it,
// then it waits out its cooldown. An ability with a duration also gets an end call when
// that runs out, for effects that last a while (a shield, a burst of fire rate).

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <boost/json/fwd.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Input/Bindings.h"
#include "engine/ECS/ComponentMark.h"

namespace ms::engine {
    class World;
}

namespace ms::ship {
    // What an ability's use and end functions get (Lua: AbilityContext).
    struct AbilityContext {
        engine::World& world;
        engine::ecs::Entity entity{}; // the ship
        std::string name;             // the ability's
        MS_LUA_WRITABLE float cooldown = 0.f; // use: what it waits after this use; the function may change it
        MS_LUA_WRITABLE float duration = 0.f; // use: how long until its end call; the function may change it
    };

    // Uses the ability; false when it wasn't used after all (nothing to use it on), so it
    // doesn't go on cooldown.
    using AbilityUse = std::function<bool(AbilityContext&)>;
    using AbilityEnd = std::function<void(AbilityContext&)>;

    struct Ability {
        std::string name;
        // its pilot's own key or mouse button; without one, the player's control `action`
        // (Controls.h: "ability_1" for the first)
        std::optional<engine::input::Input> key;
        std::string action = "ability_1";
        float cooldown = 0.f;  // seconds from one use to the next
        float duration = 0.f;  // seconds from a use to its end call; 0: no end call
        float remaining = 0.f; // until it can be used again
        float active = 0.f;    // until its end call; 0 while it isn't running
        bool keyWasDown = false; // it is used on the press, not while the key is held
        AbilityUse use;
        AbilityEnd end;

        [[nodiscard]] bool ready() const { return remaining <= 0.f; }
        // 1 when ready, 0 right after a use
        [[nodiscard]] float readiness() const {
            return cooldown > 0.f ? std::clamp(1.f - remaining / cooldown, 0.f, 1.f) : 1.f;
        }
    };

    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_abilities_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.fields = LuaFields::None, .lua = &lua_abilities_helpers, .save = true) Abilities {
        std::vector<Ability> list;

        // A saved run keeps each ability's time left (remaining, active) by name; the rest
        // comes from the pilot again. A saved one the pilot no longer has is left out.
        [[nodiscard]] boost::json::value saveState() const;
        void loadState(const boost::json::value& json);

        [[nodiscard]] Ability* find(const std::string_view name) {
            const auto found = std::ranges::find(list, name, &Ability::name);
            return found == list.end() ? nullptr : &*found;
        }
        [[nodiscard]] const Ability* find(const std::string_view name) const {
            const auto found = std::ranges::find(list, name, &Ability::name);
            return found == list.end() ? nullptr : &*found;
        }
    };

    // What a pilot's on_start, on_kill and on_wave_started get (Lua: PilotContext).
    struct PilotContext {
        engine::World& world;
        engine::ecs::Entity ship{};
        MS_LUA_MAYBE engine::ecs::Entity victim = engine::ecs::NullEntity; // on_kill: what was killed
        int wave = 0;                                         // on_wave_started: the wave
    };

    // A pilot's hooks that run on things happening in the run (SceneMain calls them).
    struct PilotHooks {
        std::function<void(PilotContext&)> onKill;        // an enemy the ship killed
        std::function<void(PilotContext&)> onWaveStarted; // a wave began
    };
}

#endif //METEORSHIP_ABILITIES_H
