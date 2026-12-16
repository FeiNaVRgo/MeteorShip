// Actions bound to keys and mouse buttons (engine/Input/Bindings.h): input names both ways,
// the bindings read from and written to a settings map, rebinding with a swap, and the
// game's own controls (game/Ship/Controls.h).

#include "TestFramework.h"

#include <map>
#include <string>

#include "engine/Input/Bindings.h"
#include "game/Ship/Controls.h"

using namespace ms;
using engine::input::ActionMap;
using engine::input::Input;
using Key = sf::Keyboard::Key;
using Button = sf::Mouse::Button;

TEST(input_names_read_back) {
    using engine::input::inputName;
    using engine::input::parseInput;
    CHECK(parseInput("W") == Input{Key::W});
    CHECK(parseInput("LShift") == Input{Key::LShift});
    CHECK(parseInput("l_shift") == Input{Key::LShift});
    CHECK(parseInput("MouseRight") == Input{Button::Right});
    CHECK(parseInput("mouse_extra1") == Input{Button::Extra1});
    CHECK(!parseInput("NoSuchKey"));
    CHECK(!parseInput("Mouse"));
    CHECK(!parseInput("Unknown"));
    CHECK(!parseInput(""));
    for (const Input input : {Input{Key::A}, Input{Key::Num1}, Input{Key::Escape}, Input{Button::Left}, Input{Button::Extra2}}) {
        CHECK(parseInput(inputName(input)) == input);
    }
    CHECK(inputName(Input{Button::Left}) == "MouseLeft");
}

TEST(action_map_reads_fills_and_writes_its_settings) {
    std::map<std::string, std::string> saved{{"thrust", "Up"}, {"fire", "NotAKey"}, {"gone", "Q"}};
    const ActionMap controls({{"thrust", Key::W}, {"fire", Button::Left}, {"turn", Key::A}}, saved);
    CHECK(controls.input("thrust") == Input{Key::Up});
    CHECK(controls.input("fire") == Input{Button::Left}); // logged; the default stays
    CHECK(controls.input("turn") == Input{Key::A});       // not in the file: the default
    CHECK(!controls.input("nothing"));
    // every action written back, so the file lists them all
    CHECK(saved["thrust"] == "Up" && saved["fire"] == "MouseLeft" && saved["turn"] == "A");
}

TEST(action_map_binds_with_a_swap_and_resets) {
    std::map<std::string, std::string> saved;
    ActionMap controls({{"thrust", Key::W}, {"reverse", Key::S}, {"fire", Button::Left}}, saved);
    // a free input: nothing swapped
    CHECK(!controls.bind("thrust", Input{Key::Up}));
    CHECK(controls.input("thrust") == Input{Key::Up} && saved["thrust"] == "Up");
    // reverse's key: reverse takes thrust's old one
    const auto swapped = controls.bind("thrust", Input{Key::S});
    CHECK(swapped && *swapped == "reverse");
    CHECK(controls.input("thrust") == Input{Key::S} && controls.input("reverse") == Input{Key::Up});
    CHECK(saved["reverse"] == "Up");
    // keys and buttons swap alike
    CHECK(controls.bind("fire", Input{Key::S}) == std::optional<std::string>("thrust"));
    CHECK(controls.input("thrust") == Input{Button::Left});
    // an unknown action changes nothing
    CHECK(!controls.bind("nothing", Input{Key::Q}));
    controls.reset();
    CHECK(controls.input("thrust") == Input{Key::W} && controls.input("reverse") == Input{Key::S});
    CHECK(saved["fire"] == "MouseLeft");
}

TEST(game_controls_have_distinct_defaults_and_ability_places) {
    const auto actions = ship::controlActions();
    for (std::size_t i = 0; i < actions.size(); ++i) {
        for (std::size_t j = i + 1; j < actions.size(); ++j) {
            CHECK(actions[i].id != actions[j].id);
            CHECK(actions[i].fallback != actions[j].fallback);
        }
    }
    const auto& defaults = ship::defaultControls();
    for (std::size_t i = 0; i < ship::AbilityControls; ++i) CHECK(defaults.input(ship::abilityAction(i)).has_value());
    CHECK(ship::abilityAction(ship::AbilityControls).empty());
    CHECK(defaults.input("ability_1") == Input{Key::LShift});
    CHECK(ship::abilityInput(defaults, Input{Key::Q}, "ability_1") == Input{Key::Q}); // its own key wins
    CHECK(ship::abilityInput(defaults, std::nullopt, "ability_2") == Input{Key::Space});
    CHECK(!ship::abilityInput(defaults, std::nullopt, ""));
}
