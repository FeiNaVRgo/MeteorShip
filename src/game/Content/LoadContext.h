#ifndef METEORSHIP_LOADCONTEXT_H
#define METEORSHIP_LOADCONTEXT_H

// What a definition file is read with besides its own JSON: the Lua scripts its functions are
// in and the sprites it names. DefinitionLoader has one, and hands it to the item kinds'
// descriptors (game/Items/ItemType.h). Everything here throws, naming the file, when it isn't
// there.

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <SFML/Graphics/Sprite.hpp>

#include "game/Content/ActionTable.h"

namespace ms::engine::scripting {
    class LuaFunctionRef;
    class ScriptManager;
}
namespace ms::engine::assets {
    class AssetManager;
}
namespace ms::engine::graphics {
    struct AnimatedSprite;
}
namespace ms::engine::files::json {
    class Reader;
}

namespace ms::content {
    struct LoadContext {
        engine::scripting::ScriptManager& scripts;
        engine::assets::AssetManager& assets; // not const: turrets add the sprites drawn for them

        using Reader = engine::files::json::Reader;

        // runs the file's "script" (if any) so its functions can be found
        void loadScript(const Reader& file) const;
        // the function of that name from the file's "script" (or the shared globals without
        // one); `use` says what it is for ("turret on_fire")
        [[nodiscard]] engine::scripting::LuaFunctionRef function(const Reader& file, const std::string& name,
                                                                 std::string_view use) const;
        // the sprite the file names under `key`
        [[nodiscard]] const engine::graphics::AnimatedSprite& sprite(const Reader& file, std::string_view key) const;
        // "icon"; nullopt without one
        [[nodiscard]] std::optional<sf::Sprite> icon(const Reader& file) const;
        // "effects": its "lua" entries look in the file's "script" unless they name another;
        // nullptr without any
        [[nodiscard]] std::shared_ptr<const ActionTable> effects(const Reader& file) const;
    };
}

#endif //METEORSHIP_LOADCONTEXT_H
