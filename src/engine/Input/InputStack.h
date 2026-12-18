#ifndef METEORSHIP_INPUTSTACK_H
#define METEORSHIP_INPUTSTACK_H

// The keyboard and the mouse go through layers, top first: a layer that takes an event
// keeps it from the layers under it, and what no layer takes goes on to the game's own
// listeners (the App's event bus). Under every layer is the world, which reads what is
// held (isDown) instead of hearing events.
//
//   the game's tools (the console)      LayerPlace::Tools
//   the UI's views                      LayerPlace::Ui
//   layers scripts add                  LayerPlace::Scripts
//   a scene's own keys (pause, loadout) LayerPlace::World
//   -- the world: isDown("fire")
//
// A press belongs to the layer that took it until it is let go: a click that lands on a
// button never fires the turrets, even while it is held, and its release goes only to
// that layer. A layer that blocks (an open console, a text field being typed into) lets no
// input past it, and for the world everything counts as let go meanwhile.
//
//   class Console : public input::InputLayer {
//       Handled handle(const sf::Event& event) override { ... return Handled::Taken; }
//       bool blocks() const override { return open; }
//   };
//   app.getInput().add(console, input::LayerPlace::Tools);
//   if (input.isDown(sf::Keyboard::Key::W)) ...

#include <cstdint>
#include <optional>
#include <vector>

#include <SFML/Window/Event.hpp>

#include "engine/Input/Bindings.h"

namespace ms::engine::input {
    enum class Handled { Passed, Taken };

    // where a layer goes, top first; of layers in one place, the one added last is on top
    enum class LayerPlace { Tools, Ui, Scripts, World };

    class InputLayer {
    public:
        virtual ~InputLayer() = default;
        // Every window event, before any layer handles it and whoever takes it: for what a
        // layer keeps track of (the mouse leaving the window, a toolkit's own input state).
        virtual void see(const sf::Event&) {}
        // An input event (isInput), going down the layers until one takes it.
        virtual Handled handle(const sf::Event& event) = 0;
        // while true, no input gets past this layer (asked after it handled each event)
        [[nodiscard]] virtual bool blocks() const { return false; }
    };

    // keys, mouse buttons, letters typed, the wheel and the mouse moving: what goes down the
    // layers (the rest, the window's focus, size and the mouse leaving it, only to see())
    [[nodiscard]] bool isInput(const sf::Event& event);

    class InputStack {
        struct Entry {
            InputLayer* layer = nullptr;
            LayerPlace place = LayerPlace::World;
            std::uint64_t id = 0;
        };
        struct Held {
            Input input;
            std::uint64_t owner = 0; // the id of the layer that took the press; 0 when none did
        };

        std::vector<Entry> layers; // top first
        std::uint64_t nextId = 1;
        std::vector<Held> held;
        bool focused = true;

        [[nodiscard]] InputLayer* find(std::uint64_t id) const;
        // down the layers, top first: the id of the layer that took the event or blocked it (0: none)
        std::uint64_t walk(const sf::Event& event);

    public:
        void add(InputLayer& layer, LayerPlace place);
        // what it held counts as let go; nothing for a layer the stack doesn't have
        void remove(InputLayer& layer);
        [[nodiscard]] bool contains(const InputLayer& layer) const;
        [[nodiscard]] std::size_t size() const { return layers.size(); }

        // One window event through the layers: every one sees it, then an input event goes
        // down until a layer takes it. Taken when a layer took it or blocked it; the game's
        // listeners hear the rest.
        Handled handle(const sf::Event& event);

        // ---- the world, under every layer ----
        // Held down for the world: its press went past every layer, no layer blocks now, and
        // the window is in front (keys pressed in another window never count).
        [[nodiscard]] bool isDown(const Input& input) const;
        // a layer lets nothing through now (an open console, typing)
        [[nodiscard]] bool blocked() const;
        [[nodiscard]] bool hasFocus() const { return focused; }
    };
}

#endif //METEORSHIP_INPUTSTACK_H
