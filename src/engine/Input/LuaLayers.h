#ifndef METEORSHIP_LUALAYERS_H
#define METEORSHIP_LUALAYERS_H

// Layers scripts add to the input stack (InputStack.h), in Lua's `input` table:
//
//   local layer = input.add_layer(function(name, event)
//       if name == "key_pressed" and event.code == sf.Keyboard.Key.M then
//           toggle_map()
//           return true -- taken: nothing under this layer hears it
//       end
//   end)                          -- a second argument picks its place: "tools", "ui",
//                                 -- "scripts" (the default) or "world"
//   input.remove_layer(layer)
//   input.is_down("W")            -- held for the world under every layer
//
// The function hears every input event that reaches it (the names and tables of the
// game.event_handler:on_<name> listeners: "key_pressed", "mouse_button_pressed",
// "text_entered", ...). The layers last until a script removes them, or until the scripts
// run again (clear, which the game calls before F5).

#include <cstdint>
#include <memory>
#include <vector>

#include <sol/forward.hpp>

#include "engine/Input/InputStack.h"

namespace ms::engine::input {
    class LuaLayers {
        class Layer;

        InputStack& stack;
        std::vector<std::unique_ptr<Layer>> layers;
        std::int64_t nextId = 1;

    public:
        explicit LuaLayers(InputStack& inputStack);
        ~LuaLayers();
        LuaLayers(const LuaLayers&) = delete;
        LuaLayers& operator=(const LuaLayers&) = delete;

        // the `input` table
        void bind(sol::state& lua);
        // every layer the scripts added, out of the stack
        void clear();
        [[nodiscard]] std::size_t size() const { return layers.size(); }
    };
}

#endif //METEORSHIP_LUALAYERS_H
