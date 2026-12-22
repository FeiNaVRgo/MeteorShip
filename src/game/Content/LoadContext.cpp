#include "game/Content/LoadContext.h"

#include "engine/Assets/AssetManager.h"
#include "engine/Files/Json.h"
#include "engine/Scripting/ScriptManager.h"

namespace ms::content {
    void LoadContext::loadScript(const Reader& file) const {
        if (const auto script = file.optional<std::string>("script")) (void)scripts.load(*script);
    }

    engine::scripting::LuaFunctionRef LoadContext::function(const Reader& file, const std::string& name,
                                                            const std::string_view use) const {
        const auto script = file.get<std::string>("script", {});
        auto function = scripts.function(script, name);
        if (!function.defined()) {
            file.fail("Lua " + std::string(use) + " function '" + name + "' is not defined" +
                      (script.empty() ? std::string() : " in " + function.scriptPath()));
        }
        return function;
    }

    const engine::graphics::AnimatedSprite& LoadContext::sprite(const Reader& file, const std::string_view key) const {
        const auto name = file.required<std::string>(key);
        if (const auto* sprite = assets.findSprite(name)) return *sprite;
        file.fail("unknown sprite asset '" + name + "' in '" + std::string(key) + "'");
    }

    std::optional<sf::Sprite> LoadContext::icon(const Reader& file) const {
        if (!file.has("icon")) return std::nullopt;
        return sprite(file, "icon").sprite;
    }

    std::shared_ptr<const ActionTable> LoadContext::effects(const Reader& file) const {
        if (!file.has("effects")) return nullptr;
        return parseActionTable(file.child("effects"),
                                {.manager = &scripts, .defaultScript = file.get<std::string>("script", {})});
    }
}
