#ifndef METEORSHIP_ASSETMANAGER_H
#define METEORSHIP_ASSETMANAGER_H

// Textures, sprite sheets and shaders under assets/. A sprite sheet is a .png with a
// .json array next to it that names its animations (name, width, height,
// number_of_sprites, and optionally texture, order_of_sprites, frame_duration, loop).
// Every .png under assets/UI is loaded as a texture by its file name.

#include <cstddef>
#include <filesystem>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>

#include "Graphics/AnimatedSprite.h"
#include "Utility/StringMap.h"

namespace ms::utility {
    class AssetManager {
        void loadFile(const std::filesystem::path& path);
        void loadSpriteSheet(const std::filesystem::path& path);
        void loadShader(const std::filesystem::path& path);
        void loadUiTextures(const std::filesystem::path& folder);
        const sf::Texture& textureFor(const std::string& sheetName, const std::filesystem::path& file);

    public:
        StringMap<std::vector<sf::Shader>> shaderMap;
        StringMap<sf::Texture> textureMap; // sprite sheets and UI images
        StringMap<graphics::AnimatedSprite> spriteMap;

        // number of asset files that failed to load in the last loadAssets()
        std::size_t failedFiles = 0;

        // loads everything under assets/; a bad file is logged and skipped
        void loadAssets();

        [[nodiscard]] const graphics::AnimatedSprite* findSprite(std::string_view name) const;
        [[nodiscard]] const sf::Texture* findTexture(std::string_view name) const;
        // throws std::runtime_error naming the asset when it doesn't exist
        [[nodiscard]] const graphics::AnimatedSprite& sprite(std::string_view name) const;
        [[nodiscard]] const sf::Texture& texture(std::string_view name) const;
    };
}

#endif //METEORSHIP_ASSETMANAGER_H
