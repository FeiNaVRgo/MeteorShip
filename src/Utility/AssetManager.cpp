#include "AssetManager.h"

#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "Utility/DataPath.h"
#include "Utility/Json.h"
#include "Utility/Log.h"

namespace ms::utility {
    namespace {
        // shader file extensions and the stage each one is
        constexpr std::array<std::pair<std::string_view, sf::Shader::Type>, 3> shaderStages{{
            {".vert", sf::Shader::Type::Vertex},
            {".frag", sf::Shader::Type::Fragment},
            {".geom", sf::Shader::Type::Geometry},
        }};

        template<typename T>
        const T* find(const StringMap<T>& map, const std::string_view name) {
            const auto found = map.find(name);
            return found == map.end() ? nullptr : &found->second;
        }

        template<typename T>
        const T& require(const StringMap<T>& map, const std::string_view name, const std::string_view kind) {
            if (const auto* item = find(map, name)) return *item;
            throw std::runtime_error("unknown " + std::string(kind) + " asset '" + std::string(name) + "'");
        }
    }

    void AssetManager::loadAssets() {
        failedFiles = 0;
        const auto root = dataPath("assets");
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
            if (!entry.is_regular_file()) continue;
            // one bad file is logged and skipped instead of aborting startup
            try {
                loadFile(entry.path());
            } catch (const std::exception& error) {
                ++failedFiles;
                logging::error("{}: {}", entry.path().string(), error.what());
            }
        }
        loadUiTextures(root / "UI");
        if (failedFiles > 0) logging::warn("{} asset file(s) failed to load, see the errors above", failedFiles);
    }

    void AssetManager::loadFile(const std::filesystem::path& path) {
        if (path.extension() == ".json") loadSpriteSheet(path);
        else loadShader(path);
    }

    void AssetManager::loadUiTextures(const std::filesystem::path& folder) {
        if (!std::filesystem::is_directory(folder)) return;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
            if (entry.is_regular_file() && entry.path().extension() == ".png") {
                textureMap.try_emplace(entry.path().stem().string(), entry.path());
            }
        }
    }

    void AssetManager::loadShader(const std::filesystem::path& path) {
        for (const auto& [extension, stage] : shaderStages) {
            if (path.extension() == extension) shaderMap[path.stem().string()].emplace_back(path, stage);
        }
    }

    const sf::Texture& AssetManager::textureFor(const std::string& sheetName, const std::filesystem::path& file) {
        if (const auto found = textureMap.find(sheetName); found != textureMap.end()) return found->second;
        sf::Texture texture;
        if (!texture.loadFromFile(file)) throw std::runtime_error("failed to load texture " + file.string());
        return textureMap.emplace(sheetName, std::move(texture)).first->second;
    }

    void AssetManager::loadSpriteSheet(const std::filesystem::path& path) {
        const auto json = json::parse(readTextFile(path, "file"), path.string());
        if (!json.is_array()) return; // not a sprite sheet config (e.g. an entity definition)

        for (const auto& entry : json.as_array()) {
            if (!entry.is_object()) throw std::runtime_error("each sprite entry must be an object");
            const json::Reader sprite(entry.as_object(), path.string());
            const auto name = sprite.required<std::string>("name");
            const auto sheetName = sprite.get("texture", name);
            const auto& texture = textureFor(sheetName, path.parent_path() / (sheetName + ".png"));
            const sf::IntRect frame({0, 0}, {sprite.required<int>("width"), sprite.required<int>("height")});

            spriteMap.try_emplace(name, graphics::AnimatedSprite(
                texture, frame, sprite.required<int>("number_of_sprites"),
                sprite.optional<std::vector<int>>("order_of_sprites"),
                sprite.get("frame_duration", 0.1f), sprite.get("loop", true)));
        }
    }

    const graphics::AnimatedSprite* AssetManager::findSprite(const std::string_view name) const {
        return find(spriteMap, name);
    }

    const sf::Texture* AssetManager::findTexture(const std::string_view name) const {
        return find(textureMap, name);
    }

    const graphics::AnimatedSprite& AssetManager::sprite(const std::string_view name) const {
        return require(spriteMap, name, "sprite");
    }

    const sf::Texture& AssetManager::texture(const std::string_view name) const {
        return require(textureMap, name, "texture");
    }
}
