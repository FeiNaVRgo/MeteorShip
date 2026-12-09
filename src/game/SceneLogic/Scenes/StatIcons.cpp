#include "game/SceneLogic/Scenes/StatIcons.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Utility/AssetManager.h"
#include "game/Game.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/Saves/Stats.h"
#include "game/Scripting/Bodies.h"

namespace ms::scene_logic::scenes {
    std::string prettyName(const std::string_view id) {
        std::string text;
        bool wordStart = true;
        for (const char letter : id) {
            if (letter == '_' || letter == '-' || letter == '.') {
                text += ' ';
                wordStart = true;
                continue;
            }
            text += wordStart ? static_cast<char>(std::toupper(static_cast<unsigned char>(letter))) : letter;
            wordStart = false;
        }
        return text;
    }

    const sf::Sprite* StatIcons::spriteNamed(const std::string_view name) {
        if (name.empty()) return nullptr;
        if (const auto kept = sprites.find(name); kept != sprites.end()) return &kept->second.sprite;
        const auto* found = game.getAssetManager().findSprite(name);
        if (!found) return nullptr;
        return &sprites.try_emplace(std::string(name), found->createInstance()).first->second.sprite;
    }

    ui::StatTally StatIcons::tally(const std::string_view id, const int count) {
        using Shape = ui::StatIcon::Shape;
        ui::StatTally tally{.name = prettyName(id), .icon = {}, .count = count};
        if (id == saves::UnknownCause) {
            tally.name = "Unknown";
            return tally;
        }
        if (id == saves::SelfCause) {
            tally.name = "Own fire";
            return tally;
        }
        // an enemy kind (not Catalog::findEnemy, which stands in the first enemy for an unknown id)
        const auto& enemies = game.getCatalog().getEnemies();
        if (const auto enemy = std::ranges::find(enemies, id, &content::EnemyDefinition::id); enemy != enemies.end()) {
            if (!enemy->name.empty()) tally.name = enemy->name;
            tally.icon = {.shape = Shape::Sprite, .sprite = spriteNamed(enemy->sprite), .tint = enemy->color.value_or(sf::Color::White)};
            if (!tally.icon.sprite) tally.icon.shape = Shape::Unknown;
            return tally;
        }
        // a body kind: its "name", and its "icon" in its "icon_color"
        const sol::state_view lua(game.getScripts().state());
        if (const auto kind = scripting::bodyKind(lua, id)) {
            if (const sol::optional<std::string> name = (*kind)["name"]; name && !name->empty()) tally.name = *name;
            if (const sol::optional<sol::table> color = (*kind)["icon_color"]) {
                const auto channel = [&](const int index) {
                    return static_cast<std::uint8_t>(std::clamp((*color).get_or(index, 255), 0, 255));
                };
                tally.icon.tint = sf::Color(channel(1), channel(2), channel(3));
            }
            if (const sol::optional<std::string> icon = (*kind)["icon"]) {
                if (*icon == "rock") tally.icon.shape = Shape::Rock;
                else if (*icon == "hole") tally.icon.shape = Shape::Hole;
                else if ((tally.icon.sprite = spriteNamed(*icon))) tally.icon.shape = Shape::Sprite;
            }
        }
        return tally;
    }
}
