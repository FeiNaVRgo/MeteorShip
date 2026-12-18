#include "engine/Input/InputStack.h"

#include <algorithm>

namespace ms::engine::input {
    namespace {
        // the key or button an event presses or lets go
        std::optional<Input> pressOf(const sf::Event& event) {
            if (const auto* key = event.getIf<sf::Event::KeyPressed>(); key && key->code != sf::Keyboard::Key::Unknown) {
                return Input{key->code};
            }
            if (const auto* press = event.getIf<sf::Event::MouseButtonPressed>()) return Input{press->button};
            return std::nullopt;
        }

        std::optional<Input> releaseOf(const sf::Event& event) {
            if (const auto* key = event.getIf<sf::Event::KeyReleased>(); key && key->code != sf::Keyboard::Key::Unknown) {
                return Input{key->code};
            }
            if (const auto* release = event.getIf<sf::Event::MouseButtonReleased>()) return Input{release->button};
            return std::nullopt;
        }
    }

    bool isInput(const sf::Event& event) {
        return event.is<sf::Event::KeyPressed>() || event.is<sf::Event::KeyReleased>() || event.is<sf::Event::TextEntered>() ||
               event.is<sf::Event::MouseButtonPressed>() || event.is<sf::Event::MouseButtonReleased>() ||
               event.is<sf::Event::MouseMoved>() || event.is<sf::Event::MouseWheelScrolled>();
    }

    void InputStack::add(InputLayer& layer, const LayerPlace place) {
        if (contains(layer)) return;
        const auto at = std::ranges::find_if(layers, [place](const Entry& entry) { return entry.place >= place; });
        layers.insert(at, Entry{.layer = &layer, .place = place, .id = nextId++});
    }

    void InputStack::remove(InputLayer& layer) {
        // what it held stays held by its id, which no layer has any more: let go for the world
        std::erase_if(layers, [&layer](const Entry& entry) { return entry.layer == &layer; });
    }

    bool InputStack::contains(const InputLayer& layer) const {
        return std::ranges::any_of(layers, [&layer](const Entry& entry) { return entry.layer == &layer; });
    }

    InputLayer* InputStack::find(const std::uint64_t id) const {
        const auto found = std::ranges::find(layers, id, &Entry::id);
        return found == layers.end() ? nullptr : found->layer;
    }

    std::uint64_t InputStack::walk(const sf::Event& event) {
        // a copy: a layer may add or remove layers (a scene changes) while it handles the event
        const auto order = layers;
        for (const auto& entry : order) {
            auto* layer = find(entry.id);
            if (!layer) continue;
            if (layer->handle(event) == Handled::Taken) return entry.id;
            if (find(entry.id) && layer->blocks()) return entry.id;
        }
        return 0;
    }

    Handled InputStack::handle(const sf::Event& event) {
        if (event.is<sf::Event::FocusLost>()) {
            focused = false;
            held.clear(); // no releases come while another window has the keyboard
        } else if (event.is<sf::Event::FocusGained>()) {
            focused = true;
        }
        for (const auto order = layers; const auto& entry : order) {
            if (auto* layer = find(entry.id)) layer->see(event);
        }
        if (!isInput(event)) return Handled::Passed;

        const auto pressed = pressOf(event);
        const auto released = releaseOf(event);
        const auto input = pressed ? pressed : released;
        if (!input) return walk(event) != 0 ? Handled::Taken : Handled::Passed;

        const auto found = std::ranges::find(held, *input, &Held::input);
        if (found != held.end() && found->owner != 0) {
            // a key repeating or let go is the layer's that took its press (if it is still
            // there: a release after its layer went is nobody's)
            const auto owner = found->owner;
            if (released) held.erase(found);
            if (auto* layer = find(owner)) (void)layer->handle(event);
            return Handled::Taken;
        }
        if (released && found != held.end()) held.erase(found);
        const auto by = walk(event);
        if (pressed && found == held.end()) held.push_back({.input = *pressed, .owner = by});
        return by != 0 ? Handled::Taken : Handled::Passed;
    }

    bool InputStack::isDown(const Input& input) const {
        if (!focused || blocked()) return false;
        const auto found = std::ranges::find(held, input, &Held::input);
        return found != held.end() && found->owner == 0;
    }

    bool InputStack::blocked() const {
        return std::ranges::any_of(layers, [](const Entry& entry) { return entry.layer->blocks(); });
    }
}
