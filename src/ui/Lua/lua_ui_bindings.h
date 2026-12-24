#ifndef METEORSHIP_LUA_UI_BINDINGS_H
#define METEORSHIP_LUA_UI_BINDINGS_H

// The UI's nodes as a controller sees them (UI_SCREENS.md, Controllers): self.<fx:id> is a
// node, and so are event.node and self.view.
//
//   node.text = "READY"          node.visible = false       node.text_fill = "warn"
//   node.value, node.selected, node.items, node.image, and every property in its Lua name
//   node:add_class("lit")        node:remove_class("lit")   node:toggle_class("lit", on)
//   node:has_class("lit")        node:lookup("hull")        node.id, node.kind, node.x/y/width/height
//
// A node whose view has closed (or was made again) raises an error when used.

#include <sol/forward.hpp>

#include "ui/Nuklear/nuklear_config.h"

namespace ms::ui::lua {
    void lua_ui_bind(sol::state& lua);

    // a colour from Lua: 0xRRGGBBAA, a colour's name or "#rrggbb[aa]"; `fallback` for nothing.
    // Throws for a text that is no colour.
    [[nodiscard]] nk_color colorArg(const sol::object& value, nk_color fallback);
}

#endif //METEORSHIP_LUA_UI_BINDINGS_H
