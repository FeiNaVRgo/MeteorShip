#include "engine/Input/Bindings.h"

#include <utility>

#include "engine/Core/Log.h"
#include "engine/Core/Reflection.h"

namespace ms::engine::input {
    namespace {
        constexpr std::string_view MousePrefix = "Mouse";
        constexpr std::string_view MouseSnakePrefix = "mouse_";
    }

    std::optional<Input> parseInput(const std::string_view name) {
        if (name.empty()) return std::nullopt;
        if (const auto key = core::enumFromName<sf::Keyboard::Key>(name); key && *key != sf::Keyboard::Key::Unknown) {
            return Input{*key};
        }
        for (const auto prefix : {MouseSnakePrefix, MousePrefix}) {
            if (name.size() > prefix.size() && name.starts_with(prefix)) {
                if (const auto button = core::enumFromName<sf::Mouse::Button>(name.substr(prefix.size()))) return Input{*button};
            }
        }
        return std::nullopt;
    }

    std::string inputName(const Input& input) {
        if (const auto* key = std::get_if<sf::Keyboard::Key>(&input)) return std::string(core::enumIdentifier(*key));
        return std::string(MousePrefix) + std::string(core::enumIdentifier(std::get<sf::Mouse::Button>(input)));
    }

    bool isDown(const Input& input) {
        if (const auto* key = std::get_if<sf::Keyboard::Key>(&input)) return sf::Keyboard::isKeyPressed(*key);
        return sf::Mouse::isButtonPressed(std::get<sf::Mouse::Button>(input));
    }

    bool pressedBy(const Input& input, const sf::Event& event) {
        if (const auto* key = std::get_if<sf::Keyboard::Key>(&input)) {
            const auto* pressed = event.getIf<sf::Event::KeyPressed>();
            return pressed && pressed->code == *key;
        }
        const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>();
        return pressed && pressed->button == std::get<sf::Mouse::Button>(input);
    }

    ActionMap::ActionMap(std::vector<Action> list, std::map<std::string, std::string>& bindings)
        : actions(std::move(list)), saved(&bindings) {
        current.reserve(actions.size());
        for (const auto& action : actions) {
            const auto found = bindings.find(action.id);
            if (found == bindings.end()) {
                current.push_back(action.fallback);
                continue;
            }
            const auto parsed = parseInput(found->second);
            if (!parsed) {
                log::warn("Controls: '{}' is bound to '{}', which is no key or mouse button; it stays on {}",
                          action.id, found->second, inputName(action.fallback));
            }
            current.push_back(parsed.value_or(action.fallback));
        }
        write();
    }

    void ActionMap::write() {
        for (std::size_t i = 0; i < actions.size(); ++i) (*saved)[actions[i].id] = inputName(current[i]);
    }

    const Input* ActionMap::find(const std::string_view action) const {
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (actions[i].id == action) return &current[i];
        }
        return nullptr;
    }

    std::optional<Input> ActionMap::input(const std::string_view action) const {
        const auto* found = find(action);
        return found ? std::optional(*found) : std::nullopt;
    }

    bool ActionMap::isDown(const std::string_view action) const {
        const auto* found = find(action);
        return found && input::isDown(*found);
    }

    bool ActionMap::pressedBy(const std::string_view action, const sf::Event& event) const {
        const auto* found = find(action);
        return found && input::pressedBy(*found, event);
    }

    std::optional<std::string> ActionMap::bind(const std::string_view action, const Input& input) {
        std::size_t at = actions.size();
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (actions[i].id == action) at = i;
        }
        if (at == actions.size() || current[at] == input) return std::nullopt;
        std::optional<std::string> swapped;
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (i != at && current[i] == input) {
                current[i] = current[at];
                swapped = actions[i].id;
            }
        }
        current[at] = input;
        write();
        return swapped;
    }

    void ActionMap::reset() {
        for (std::size_t i = 0; i < actions.size(); ++i) current[i] = actions[i].fallback;
        write();
    }
}
