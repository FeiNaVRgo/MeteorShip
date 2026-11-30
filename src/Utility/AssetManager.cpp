#include "AssetManager.h"

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "Utility/DataPath.h"
#include "Utility/Json.h"
#include "Utility/Log.h"

namespace ms::utility {
    namespace {
        [[nodiscard]] bool isShaderStage(const std::filesystem::path& path) {
            const auto extension = path.extension();
            return extension == ".vert" || extension == ".frag" || extension == ".geom";
        }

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
        loadShaders(root / "shaders");
        loadUiTextures(root / "UI");
        if (failedFiles > 0) logging::warn("{} asset file(s) failed to load, see the errors above", failedFiles);
    }

    void AssetManager::loadFile(const std::filesystem::path& path) {
        if (path.extension() == ".json") loadSpriteSheet(path);
    }

    void AssetManager::loadUiTextures(const std::filesystem::path& folder) {
        if (!std::filesystem::is_directory(folder)) return;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
            if (entry.is_regular_file() && entry.path().extension() == ".png") {
                textureMap.try_emplace(entry.path().stem().string(), entry.path());
            }
        }
    }

    void AssetManager::reloadShaders() {
        reloadingShaders = true;
        const auto before = failedFiles;
        loadShaders(dataPath("assets/shaders"));
        reloadingShaders = false;
        logging::info("Shaders reloaded{}", failedFiles > before ? " (some failed, see above)" : "");
    }

    void AssetManager::loadShaders(const std::filesystem::path& folder) {
        if (!std::filesystem::is_directory(folder)) return;
        if (!sf::Shader::isAvailable()) {
            logging::warn("Shaders are not supported by this GPU/driver; post-processing is off");
            return;
        }
        // name.vert, name.frag and name.geom in one folder are linked into one program "name"
        struct Stages {
            std::filesystem::path vertex, geometry, fragment;
        };
        std::map<std::filesystem::path, Stages> programs; // keyed by folder/name, sorted for stable logs
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
            if (!entry.is_regular_file() || !isShaderStage(entry.path())) continue;
            auto& stages = programs[entry.path().parent_path() / entry.path().stem()];
            const auto extension = entry.path().extension();
            if (extension == ".vert") stages.vertex = entry.path();
            else if (extension == ".geom") stages.geometry = entry.path();
            else stages.fragment = entry.path();
        }
        for (const auto& [key, stages] : programs) loadShader(key.filename().string(), stages.vertex,
                                                              stages.geometry, stages.fragment);
    }

    bool AssetManager::loadShader(const std::string& name, const std::filesystem::path& vertex,
                                  const std::filesystem::path& geometry, const std::filesystem::path& fragment) {
        sf::Shader shader;
        bool loaded = false;
        if (!vertex.empty() && !geometry.empty() && !fragment.empty()) {
            loaded = shader.loadFromFile(vertex, geometry, fragment);
        } else if (!vertex.empty() && !fragment.empty()) {
            loaded = shader.loadFromFile(vertex, fragment);
        } else if (geometry.empty() && (!vertex.empty() || !fragment.empty())) {
            loaded = vertex.empty() ? shader.loadFromFile(fragment, sf::Shader::Type::Fragment)
                                    : shader.loadFromFile(vertex, sf::Shader::Type::Vertex);
        } else {
            ++failedFiles;
            logging::error("shader '{}': a geometry stage needs a .vert and a .frag next to it", name);
            return false;
        }
        if (!loaded) {
            // SFML has already printed the compiler's message
            ++failedFiles;
            logging::error("shader '{}' failed to compile or link, see the GL log above", name);
            return false;
        }
        if (const auto found = shaderMap.find(name); found != shaderMap.end()) {
            // a reload replaces the program inside the same object, so everyone
            // holding a pointer to it gets the new one
            if (reloadingShaders) found->second = std::move(shader);
            else logging::warn("two shaders are named '{}'; the second one is ignored", name);
            return true;
        }
        shaderMap.emplace(name, std::move(shader));
        return true;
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

    sf::Shader* AssetManager::findShader(const std::string_view name) {
        const auto found = shaderMap.find(name);
        return found == shaderMap.end() ? nullptr : &found->second;
    }

    const graphics::AnimatedSprite& AssetManager::sprite(const std::string_view name) const {
        return require(spriteMap, name, "sprite");
    }

    const sf::Texture& AssetManager::texture(const std::string_view name) const {
        return require(textureMap, name, "texture");
    }
}
