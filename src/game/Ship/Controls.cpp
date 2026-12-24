#include "game/Ship/Controls.h"

#include <map>

#include "engine/ECS/World.h"
#include "engine/Input/InputStack.h"

namespace ms::ship {
    std::vector<engine::input::ActionMap::Action> controlActions() {
        using Key = sf::Keyboard::Key;
        return {
            {"thrust", Key::W},
            {"reverse", Key::S},
            {"turn_left", Key::A},
            {"turn_right", Key::D},
            {"fire", sf::Mouse::Button::Left},
            {"interact", Key::E},
            {"loadout", Key::Tab},
            {"map", Key::M},
            {"minimap", Key::N},
            {"map_zoom_in", Key::Equal},
            {"map_zoom_out", Key::Hyphen},
            {"waypoint", Key::B},
            {"ability_1", Key::LShift},
            {"ability_2", Key::Space},
            {"ability_3", Key::Q},
            {"ability_4", Key::R},
        };
    }

    std::string abilityAction(const std::size_t index) {
        return index < AbilityControls ? "ability_" + std::to_string(index + 1) : std::string{};
    }

    const engine::input::ActionMap& defaultControls() {
        static std::map<std::string, std::string> none;
        static const engine::input::ActionMap defaults(controlActions(), none);
        return defaults;
    }

    const engine::input::ActionMap& controlsOf(const engine::World& world) {
        const auto* controls = world.getServices().find<engine::input::ActionMap>();
        return controls ? *controls : defaultControls();
    }

    bool isHeld(engine::World& world, const engine::input::Input& input) {
        const auto* stack = world.getServices().find<engine::input::InputStack>();
        return stack && stack->isDown(input);
    }

    bool isHeld(engine::World& world, const std::string_view action) {
        const auto input = controlsOf(world).input(action);
        return input && isHeld(world, *input);
    }

    std::optional<engine::input::Input> abilityInput(const engine::input::ActionMap& controls,
                                                     const std::optional<engine::input::Input>& own,
                                                     const std::string_view action) {
        if (own) return own;
        if (action.empty()) return std::nullopt;
        return controls.input(action);
    }
}
