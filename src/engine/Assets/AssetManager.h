#ifndef METEORSHIP_ASSETMANAGER_H
#define METEORSHIP_ASSETMANAGER_H

// Textures, sprite sheets and shaders under the game's asset folders (Folders; by default
// assets/, assets/UI and assets/shaders). A sprite sheet is a .png with a .json array next
// to it that names its animations (name, width, height, number_of_sprites, and optionally
// texture, order_of_sprites, frame_duration, loop). Every .png in the UI folder is loaded
// as a texture by its file name. In the shader folder name.frag (and optionally name.vert /
// name.geom) become one program "name", in whatever subfolder. The engine's own shaders
// (the render pipeline's, engine/Assets/EngineFiles.h) are loaded first, as programs
// "engine/<name>"; a game replaces one with a file of that name in the shader folder's
// engine/ subfolder (assets/shaders/engine/composite.frag replaces "engine/composite").
// Each sprite sheet gets a normal map for lighting: <sheet>_n.png next to it, the file a
// sprite's "normal_map" names, or else one made from the sprite's shape ("normal_map":
// false turns it off). Each sprite texture and normal map also gets a RotSprite copy,
// FineScale times bigger, that the pixel grid draws turned sprites from (fineTexture).

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <unordered_map>
#include <unordered_set>

#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>

#include "engine/Graphics/AnimatedSprite.h"
#include "engine/Graphics/ShaderUniforms.h"
#include "engine/Core/StringMap.h"

namespace sf {
    class Image;
}
namespace ms::engine::files::json {
    class Reader;
}

namespace ms::engine::assets {
    class AssetManager {
    public:
        // where the game keeps its assets, under its data folder (engine/Files/DataPath.h)
        struct Folders {
            std::string assets = "assets";          // every sprite sheet under it
            std::string uiTextures = "assets/UI";   // every .png, as a texture by its file name
            std::string shaders = "assets/shaders"; // shader programs, also replacing the engine's
        };

    private:
        // one shader program's stages as text; empty for a stage it hasn't
        struct ShaderSources {
            std::string vertex, geometry, fragment;
        };

        Folders folders;
        void loadFile(const std::filesystem::path& path);
        void loadSpriteSheet(const std::filesystem::path& path);
        // the engine's own programs (EngineFiles.h), then the game's folder
        void loadEngineShaders();
        void loadShaders(const std::filesystem::path& folder);
        // False (and logged) when it doesn't compile; a reload keeps the old program then.
        // `replace`: a program of that name already loaded is replaced in place.
        bool loadShader(const std::string& name, const ShaderSources& sources, bool replace);
        void loadUiTextures(const std::filesystem::path& folder);
        bool reloadingShaders = false;
        // the engine's programs ("engine/composite"...), which a game file may replace
        std::unordered_set<std::string, core::StringHash, std::equal_to<>> engineShaders;
        // each loaded shader's uniforms (see Graphics/ShaderUniforms.h), kept at the same
        // address (refreshed in place) across reloads
        std::unordered_map<const sf::Shader*, graphics::UniformTable> shaderUniforms;
        void rememberUniforms(const sf::Shader& shader);
        // the sheet's normal map, loaded or made once per sheet; nullptr when turned off
        const sf::Texture* normalMapFor(const std::string& sheetName, const std::filesystem::path& folder,
                                        const sf::Texture& sheet, const files::json::Reader& sprite);
        const sf::Texture& textureFor(const std::string& sheetName, const std::filesystem::path& file);
        // the sprites made by addSprite, which may be made again
        std::unordered_set<std::string, core::StringHash, std::equal_to<>> drawnSprites;
        // fineTexture's copies, by the texture they were made from
        std::unordered_map<const sf::Texture*, sf::Texture> fineMap;
        // (Re)makes the fine copies of a sprite texture, whose pixels are `image`, and of
        // its normal map, which follows the texture's choices so the two still line up.
        void makeFine(const sf::Texture& texture, const sf::Image& image, const sf::Texture* normals);

    public:
        AssetManager() = default;
        explicit AssetManager(Folders folders) : folders(std::move(folders)) {}

        [[nodiscard]] const Folders& getFolders() const { return folders; }

        // the engine's programs are named "<EngineShaders>/<name>" ("engine/composite"), and
        // the shader folder's subfolder of that name replaces them
        static constexpr std::string_view EngineShaders = "engine";

        core::StringMap<sf::Shader> shaderMap;
        core::StringMap<sf::Texture> textureMap; // sprite sheets and UI images
        core::StringMap<sf::Texture> normalMapMap; // by sheet name
        core::StringMap<graphics::AnimatedSprite> spriteMap;

        // number of asset files that failed to load in the last loadAssets()
        std::size_t failedFiles = 0;

        // loads everything under the asset folders and the engine's shaders; a bad file is
        // logged and skipped
        void loadAssets();
        // Recompiles every shader, the engine's and the shader folder's (F5). A shader that
        // now fails keeps its old version; pointers from findShader stay valid.
        void reloadShaders();

        // Makes the one-frame sprite `name` from an image drawn in memory (it is its own
        // texture, of the same name), with a normal map made from its shape unless
        // `normalMap` is false. Making one again replaces it inside the same objects, so
        // sprites copied from it before show the new pixels; one whose size changed keeps
        // its old frame until it is set again. Throws std::runtime_error when the name is
        // already a sprite or texture loaded from a file, or the image is empty.
        const graphics::AnimatedSprite& addSprite(const std::string& name, const sf::Image& image,
                                                  bool normalMap = true);

        // how many times bigger fineTexture's copies are
        static constexpr unsigned FineScale = 8;
        // A sprite texture (or a sprite's normal map) blown up FineScale times with
        // Scale2x, three times over: the first half of RotSprite. Diagonal edges come out
        // smooth and one-pixel outlines stay whole, so reading it at one point per grid
        // pixel (RenderPipeline.h) turns a sprite without breaking its lines. nullptr for
        // textures that aren't a sprite's, or would be too big.
        [[nodiscard]] const sf::Texture* fineTexture(const sf::Texture& texture) const;

        [[nodiscard]] const graphics::AnimatedSprite* findSprite(std::string_view name) const;
        [[nodiscard]] const sf::Texture* findTexture(std::string_view name) const;
        // nullptr when the shader is missing or failed to compile (it was logged at load)
        [[nodiscard]] sf::Shader* findShader(std::string_view name);

        // the shader's uniforms (Graphics/ShaderUniforms.h): what it uses and holds, to set
        // values through; nullptr for a shader this manager didn't load
        [[nodiscard]] graphics::UniformTable* uniformsOf(const sf::Shader* shader);
        // throws std::runtime_error naming the asset when it doesn't exist
        [[nodiscard]] const graphics::AnimatedSprite& sprite(std::string_view name) const;
        [[nodiscard]] const sf::Texture& texture(std::string_view name) const;
    };
}

#endif //METEORSHIP_ASSETMANAGER_H
