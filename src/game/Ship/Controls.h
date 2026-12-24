#ifndef METEORSHIP_CONTROLS_H
#define METEORSHIP_CONTROLS_H

// The player's controls: the actions the ship and the run use, each with its default key
// or mouse button. Settings -> KEYBINDS changes them (they are saved as "controls" in
// settings.json); while the game runs, Game's engine::input::ActionMap holds them, a
// service of every world:
//
// Systems ask isHeld(world, "thrust"): held for the world, under the views and the console.
//
//   thrust, reverse, turn_left, turn_right   W, S, A, D (flyWithKeyboard)
//   fire                                     the left mouse button (TurretSystem)
//   interact                                 E: picks up the item in reach
//   loadout                                  Tab: the loadout
//   map                                      M: the map screen
//   minimap                                  N: the minimap shown or not
//   map_zoom_in, map_zoom_out                = and -: how much of space the minimap shows
//   waypoint                                 B: a waypoint where the ship is
//   ability_1 ... ability_4                  LShift, Space, Q, R: a pilot's abilities, by
//                                            their place in its list (unless it names a key)
//
// Escape (pause, back), F1-F3, F5 and F12 stay where they are.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/Input/Bindings.h"

namespace ms::engine {
    class World;
}

namespace ms::ship {
    // how many abilities the player has controls for
    inline constexpr std::size_t AbilityControls = 4;

    // every action, in the order Settings -> KEYBINDS lists them
    [[nodiscard]] std::vector<engine::input::ActionMap::Action> controlActions();
    // "ability_1" for the first ability (index 0); empty past the last control
    [[nodiscard]] std::string abilityAction(std::size_t index);

    // the world's controls (Game provides them), else the defaults
    [[nodiscard]] const engine::input::ActionMap& controlsOf(const engine::World& world);
    // the defaults, for a world the game didn't make (tests)
    [[nodiscard]] const engine::input::ActionMap& defaultControls();

    // The action's input is held for the world (engine/Input/InputStack.h): its press went
    // past every input layer (not onto a view, not into the console), and the window is in
    // front. False for a world the game didn't make (tests) and an unknown action.
    [[nodiscard]] bool isHeld(engine::World& world, std::string_view action);
    [[nodiscard]] bool isHeld(engine::World& world, const engine::input::Input& input);

    // what an ability is used with now: its pilot's own key, else its action's input;
    // nullopt for neither
    [[nodiscard]] std::optional<engine::input::Input> abilityInput(const engine::input::ActionMap& controls,
                                                                   const std::optional<engine::input::Input>& own,
                                                                   std::string_view action);
}

#endif //METEORSHIP_CONTROLS_H
