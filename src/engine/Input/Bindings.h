#ifndef METEORSHIP_BINDINGS_H
#define METEORSHIP_BINDINGS_H

// Named actions ("thrust", "fire") bound to a key or a mouse button the player can change.
// A game lists its actions with their default inputs; the bindings themselves live in the
// game's settings as action -> input name ("thrust": "W", "fire": "MouseLeft"), so they are
// saved with the rest:
//
//   ActionMap controls({{"thrust", Key::W}, {"fire", sf::Mouse::Button::Left}}, settings->keys);
//   if (controls.isDown("thrust")) ...
//   if (controls.pressedBy("loadout", event)) ...   // a KeyPressed or MouseButtonPressed
//   controls.bind("thrust", *parseInput("Up"));      // the action that had Up gets W
//
// Input names are SFML's enumerator names: keys as written ("W", "LShift", "Num1",
// "Escape"), mouse buttons with "Mouse" before them ("MouseLeft", "MouseExtra1").

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>

namespace ms::engine::input {
    // a key or a mouse button
    using Input = std::variant<sf::Keyboard::Key, sf::Mouse::Button>;

    // "W", "LShift", "MouseLeft" (snake_case works too: "l_shift", "mouse_left"); nullopt
    // for a name that is no key or button
    [[nodiscard]] std::optional<Input> parseInput(std::string_view name);
    // the name parseInput reads back
    [[nodiscard]] std::string inputName(const Input& input);
    // held down now (whatever window has the keyboard: callers check focus)
    [[nodiscard]] bool isDown(const Input& input);
    // the event is this input going down
    [[nodiscard]] bool pressedBy(const Input& input, const sf::Event& event);
    [[nodiscard]] inline bool isMouse(const Input& input) { return std::holds_alternative<sf::Mouse::Button>(input); }

    class ActionMap {
    public:
        struct Action {
            std::string id;
            Input fallback; // what it is bound to until the player changes it
        };

    private:
        std::vector<Action> actions;
        std::vector<Input> current; // by the actions' order
        std::map<std::string, std::string>* saved; // the settings' map, written on every change

        [[nodiscard]] const Input* find(std::string_view action) const;
        void write();

    public:
        // Reads the bindings from `bindings` (an input name per action id; a missing or
        // unknown one keeps its fallback, logged) and writes every action's back, so the
        // settings file lists them all. `bindings` must outlive the map.
        ActionMap(std::vector<Action> actions, std::map<std::string, std::string>& bindings);

        [[nodiscard]] const std::vector<Action>& list() const { return actions; }
        // nullopt for an action the map doesn't have
        [[nodiscard]] std::optional<Input> input(std::string_view action) const;
        [[nodiscard]] bool isDown(std::string_view action) const;
        [[nodiscard]] bool pressedBy(std::string_view action, const sf::Event& event) const;

        // Binds the action to the input. Another action that had the input takes this
        // one's old input instead, so every action keeps one; its id is returned. Nothing
        // happens for an action the map doesn't have.
        std::optional<std::string> bind(std::string_view action, const Input& input);
        // every action back on its fallback
        void reset();
    };
}

#endif //METEORSHIP_BINDINGS_H
