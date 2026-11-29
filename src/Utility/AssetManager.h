//
// Created by iformat on 6/25/26.
//

#ifndef METEORSHIP_ASSETMANAGER_H
#define METEORSHIP_ASSETMANAGER_H
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <boost/json.hpp>
#include <cmath>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include "AnimatedSprite.h"
#include "DataPath.h"
#include "Log.h"

namespace ms::utility {
    class AssetManager {
        std::string assetPath;
    public:
        std::unordered_map<std::string, std::vector<sf::Shader>> shaderMap;
        std::unordered_map<std::string, sf::Texture> textureMap;//used for spritesheets usually
        std::unordered_map<std::string, AnimatedSprite> spriteMap;
        // change of plans
        // i will just load spritesheets
        // and have a json that specifies how to use them
        // loading sprites will be on demand

    public:
        explicit AssetManager() = default;

        // number of asset files that failed to load in the last loadAssets()
        std::size_t failedFiles = 0;

        void loadAssets() {
            using it = std::filesystem::recursive_directory_iterator;
            failedFiles = 0;
            assetPath = dataPath("assets").string();

            for (auto const& path : it(assetPath)) {
                if (std::filesystem::exists(path)) {
                    if (std::filesystem::is_regular_file(path)) {
                        // one bad file is logged and skipped instead of aborting startup
                        try {
                            loadSpritesFromJSON(path);
                            loadShader(path);
                        } catch (const std::exception& error) {
                            ++failedFiles;
                            logging::error("{}: {}", path.path().string(), error.what());
                        }
                    }
                }
            }
            loadUIAssets();
            if (failedFiles > 0) {
                logging::warn("{} asset file(s) failed to load, see the errors above", failedFiles);
            }
        }

    private:
        void loadUIAssets() {
            using it = std::filesystem::recursive_directory_iterator;
            for (auto const& path : it(std::filesystem::path(assetPath) / "UI")) {
                if (std::filesystem::exists(path)) {
                    if (std::filesystem::is_regular_file(path)) {
                        if (path.path().extension() == ".png") {
                            std::string name = path.path().stem().string();
                            textureMap.try_emplace(name, path.path().string());
                        }
                    }
                }
            }
        }

        void loadShader(std::filesystem::path const& path) {
            if (path.extension() == ".vert") {
                shaderMap[path.stem().string()].emplace_back(path, sf::Shader::Type::Vertex);
            } else if (path.extension() == ".frag") {
                shaderMap[path.stem().string()].emplace_back(path, sf::Shader::Type::Fragment);
            } else if (path.extension() == ".geom") {
                shaderMap[path.stem().string()].emplace_back(path, sf::Shader::Type::Geometry);
            }
        }

        // accepts 32 and 32.0; anything else is an error naming the field
        static int toInt(const boost::json::value& value, std::string_view field) {
            if (value.is_int64()) return static_cast<int>(value.as_int64());
            if (value.is_uint64()) return static_cast<int>(value.as_uint64());
            if (value.is_double()) {
                const double number = value.as_double();
                if (std::floor(number) == number) return static_cast<int>(number);
            }
            throw std::runtime_error("'" + std::string(field) + "' must be a whole number");
        }

        static const boost::json::value& requiredField(const boost::json::object& object, std::string_view key) {
            const auto* value = object.if_contains(key);
            if (!value) throw std::runtime_error("missing '" + std::string(key) + "'");
            return *value;
        }

        void loadSpritesFromJSON(std::filesystem::path const& path) {
            if (path.extension() != ".json") return;
            std::ifstream file(path, std::ios::binary);
            if (!file)
                throw std::runtime_error("Failed to open file: " + path.string());

            std::stringstream ss;
            ss << file.rdbuf();

            const auto json = boost::json::parse(ss.str());
            if (!json.is_array()) return; // not a sprite sheet config (e.g. an entity definition)

            for (const auto& entry : json.as_array()) {
                if (!entry.is_object()) throw std::runtime_error("each sprite entry must be an object");
                const auto& sprite_object = entry.as_object();

                const auto& name_value = requiredField(sprite_object, "name");
                if (!name_value.is_string()) throw std::runtime_error("'name' must be a string");
                const std::string name(name_value.as_string());

                std::string sheetName = name;
                if (const auto* texture = sprite_object.if_contains("texture")) {
                    if (!texture->is_string()) throw std::runtime_error("'texture' must be a string");
                    sheetName = std::string(texture->as_string());
                }
                const auto rect = sf::IntRect(
                    {0, 0},
                    {toInt(requiredField(sprite_object, "width"), "width"),
                     toInt(requiredField(sprite_object, "height"), "height")});

                std::optional<std::vector<int>> order_of_sprites = std::nullopt;
                if (const auto* order = sprite_object.if_contains("order_of_sprites")) {
                    if (!order->is_array()) throw std::runtime_error("'order_of_sprites' must be an array");
                    order_of_sprites = std::vector<int>();
                    for (auto const& value : order->as_array()) {
                        order_of_sprites->push_back(toInt(value, "order_of_sprites[]"));
                    }
                }

                float frameDuration = 0.1f;
                if (const auto* value = sprite_object.if_contains("frame_duration")) {
                    if (!value->is_number()) throw std::runtime_error("'frame_duration' must be a number");
                    frameDuration = static_cast<float>(value->to_number<double>());
                }
                bool loop = true;
                if (const auto* value = sprite_object.if_contains("loop")) {
                    if (!value->is_bool()) throw std::runtime_error("'loop' must be true or false");
                    loop = value->as_bool();
                }

                const auto texturePath = path.parent_path() / (sheetName + ".png");
                auto textureIt = textureMap.find(sheetName);
                if (textureIt == textureMap.end()) {
                    sf::Texture texture;
                    if (!texture.loadFromFile(texturePath)) {
                        throw std::runtime_error("failed to load texture " + texturePath.string());
                    }
                    textureIt = textureMap.emplace(sheetName, std::move(texture)).first;
                }

                spriteMap.try_emplace(name, AnimatedSprite(
                    textureIt->second,
                    rect,
                    toInt(requiredField(sprite_object, "number_of_sprites"), "number_of_sprites"),
                    order_of_sprites,
                    frameDuration,
                    loop
                ));
            }
        }
    };
}


#endif //METEORSHIP_ASSETMANAGER_H
