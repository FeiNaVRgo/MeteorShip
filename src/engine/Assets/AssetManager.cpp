#include "engine/Assets/AssetManager.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include <SFML/Graphics/Image.hpp>

#include "engine/Graphics/ShaderUniforms.h"
#include "engine/Assets/EngineFiles.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/FileIO.h"
#include "engine/Files/Json.h"
#include "engine/Core/Log.h"

namespace ms::engine::assets {
    namespace {
        // Scale2x three times over, as indices into the original image: the result's
        // pixel i (8x the size, row by row) shows the original's pixel result[i]. Each
        // pass splits every pixel in four and gives a corner the colour of the two
        // neighbours beside it when those agree and the other two don't: a diagonal edge
        // runs through that corner. Diagonals come out smooth instead of stair-stepped,
        // and outlines one pixel wide stay joined. Edges repeat the border pixels.
        std::vector<std::uint32_t> scale2xThrice(const sf::Image& image) {
            const std::uint8_t* pixels = image.getPixelsPtr();
            // what is compared: the colour, with every fully see-through pixel the same
            const auto colorOf = [pixels](const std::uint32_t index) -> std::uint32_t {
                const std::uint8_t* p = pixels + static_cast<std::size_t>(index) * 4;
                if (p[3] == 0) return 0;
                return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 |
                       static_cast<std::uint32_t>(p[2]) << 8 | p[3];
            };
            int width = static_cast<int>(image.getSize().x);
            int height = static_cast<int>(image.getSize().y);
            std::vector<std::uint32_t> current(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
            std::iota(current.begin(), current.end(), 0u);
            for (int pass = 0; pass < 3; ++pass) {
                std::vector<std::uint32_t> next(current.size() * 4);
                const auto at = [&](const int x, const int y) {
                    return current[static_cast<std::size_t>(std::clamp(y, 0, height - 1)) * static_cast<std::size_t>(width) +
                                   static_cast<std::size_t>(std::clamp(x, 0, width - 1))];
                };
                const auto put = [&](const int x, const int y, const std::uint32_t index) {
                    next[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 2 + static_cast<std::size_t>(x)] = index;
                };
                for (int y = 0; y < height; ++y) {
                    for (int x = 0; x < width; ++x) {
                        const std::uint32_t e = at(x, y);
                        const std::uint32_t d = at(x - 1, y);
                        const std::uint32_t f = at(x + 1, y);
                        const std::uint32_t b = at(x, y - 1);
                        const std::uint32_t h = at(x, y + 1);
                        const std::uint32_t cb = colorOf(b), cd = colorOf(d), cf = colorOf(f), ch = colorOf(h);
                        std::uint32_t e0 = e, e1 = e, e2 = e, e3 = e;
                        if (cb != ch && cd != cf) {
                            if (cd == cb) e0 = d;
                            if (cb == cf) e1 = f;
                            if (cd == ch) e2 = d;
                            if (ch == cf) e3 = f;
                        }
                        put(2 * x, 2 * y, e0);
                        put(2 * x + 1, 2 * y, e1);
                        put(2 * x, 2 * y + 1, e2);
                        put(2 * x + 1, 2 * y + 1, e3);
                    }
                }
                width *= 2;
                height *= 2;
                current = std::move(next);
            }
            return current;
        }

        // `image` with its pixels picked by `fine` (scale2xThrice)
        sf::Image fineCopy(const sf::Image& image, const std::vector<std::uint32_t>& fine, const sf::Vector2u fineSize) {
            const std::uint8_t* pixels = image.getPixelsPtr();
            std::vector<std::uint8_t> bytes(fine.size() * 4);
            for (std::size_t i = 0; i < fine.size(); ++i) {
                std::copy_n(pixels + static_cast<std::size_t>(fine[i]) * 4, 4, bytes.data() + i * 4);
            }
            return sf::Image(fineSize, bytes.data());
        }

        // Box blur, `radius` pixels each way, edges clamped.
        std::vector<float> blurred(const std::vector<float>& values, const unsigned width, const unsigned height,
                                   const int radius) {
            std::vector<float> across(values.size()), result(values.size());
            const auto at = [](const std::vector<float>& v, const unsigned w, int x, int y, const int maxX,
                               const int maxY) {
                x = std::clamp(x, 0, maxX);
                y = std::clamp(y, 0, maxY);
                return v[static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)];
            };
            const int maxX = static_cast<int>(width) - 1, maxY = static_cast<int>(height) - 1;
            const float count = static_cast<float>(radius * 2 + 1);
            for (int y = 0; y <= maxY; ++y) {
                for (int x = 0; x <= maxX; ++x) {
                    float sum = 0.f;
                    for (int k = -radius; k <= radius; ++k) sum += at(values, width, x + k, y, maxX, maxY);
                    across[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] = sum / count;
                }
            }
            for (int y = 0; y <= maxY; ++y) {
                for (int x = 0; x <= maxX; ++x) {
                    float sum = 0.f;
                    for (int k = -radius; k <= radius; ++k) sum += at(across, width, x, y + k, maxX, maxY);
                    result[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] = sum / count;
                }
            }
            return result;
        }

        // A normal map made from a sprite's shape: its outline is bevelled (the blurred
        // alpha) and bright details stand out a little (luminance), so lights catch the
        // edges and panel lines. Stored the usual way: green = up.
        sf::Image makeNormalMap(const sf::Image& sheet) {
            const auto [width, height] = sheet.getSize();
            std::vector<float> alpha(static_cast<std::size_t>(width) * height), detail(alpha.size());
            for (unsigned y = 0; y < height; ++y) {
                for (unsigned x = 0; x < width; ++x) {
                    const sf::Color pixel = sheet.getPixel({x, y});
                    const float a = pixel.a / 255.f;
                    alpha[static_cast<std::size_t>(y) * width + x] = a;
                    detail[static_cast<std::size_t>(y) * width + x] =
                        a * (0.299f * pixel.r + 0.587f * pixel.g + 0.114f * pixel.b) / 255.f;
                }
            }
            const auto bevel = blurred(blurred(alpha, width, height, 1), width, height, 1);
            std::vector<float> heightField(alpha.size());
            for (std::size_t i = 0; i < heightField.size(); ++i) {
                heightField[i] = bevel[i] * alpha[i] + 0.35f * detail[i];
            }
            constexpr float Steepness = 2.f;
            sf::Image normals({width, height}, sf::Color(128, 128, 255));
            const auto heightAt = [&](const int x, const int y) {
                const int cx = std::clamp(x, 0, static_cast<int>(width) - 1);
                const int cy = std::clamp(y, 0, static_cast<int>(height) - 1);
                return heightField[static_cast<std::size_t>(cy) * width + static_cast<std::size_t>(cx)];
            };
            const auto encode = [](const float v) {
                return static_cast<std::uint8_t>(std::clamp(v * 0.5f + 0.5f, 0.f, 1.f) * 255.f + 0.5f);
            };
            for (unsigned y = 0; y < height; ++y) {
                for (unsigned x = 0; x < width; ++x) {
                    const int ix = static_cast<int>(x), iy = static_cast<int>(y);
                    const float dx = (heightAt(ix + 1, iy) - heightAt(ix - 1, iy)) * Steepness;
                    const float dy = (heightAt(ix, iy + 1) - heightAt(ix, iy - 1)) * Steepness;
                    const float length = std::sqrt(dx * dx + dy * dy + 1.f);
                    // the surface's normal with y down is (-dx, -dy, 1); green is stored up
                    normals.setPixel({x, y}, sf::Color(encode(-dx / length), encode(dy / length),
                                                       encode(1.f / length)));
                }
            }
            return normals;
        }

        [[nodiscard]] bool isShaderStage(const std::filesystem::path& path) {
            const auto extension = path.extension();
            return extension == ".vert" || extension == ".frag" || extension == ".geom";
        }

        template<typename T>
        const T* find(const core::StringMap<T>& map, const std::string_view name) {
            const auto found = map.find(name);
            return found == map.end() ? nullptr : &found->second;
        }

        template<typename T>
        const T& require(const core::StringMap<T>& map, const std::string_view name, const std::string_view kind) {
            if (const auto* item = find(map, name)) return *item;
            throw std::runtime_error("unknown " + std::string(kind) + " asset '" + std::string(name) + "'");
        }
    }

    void AssetManager::loadAssets() {
        failedFiles = 0;
        const auto root = files::dataPath(folders.assets);
        const bool hasRoot = std::filesystem::is_directory(root);
        if (!hasRoot) log::warn("no asset folder {}", root.string());
        for (const auto& entry : hasRoot ? std::filesystem::recursive_directory_iterator(root)
                                         : std::filesystem::recursive_directory_iterator()) {
            if (!entry.is_regular_file()) continue;
            // one bad file is logged and skipped instead of aborting startup
            try {
                loadFile(entry.path());
            } catch (const std::exception& error) {
                ++failedFiles;
                log::error("{}: {}", entry.path().string(), error.what());
            }
        }
        loadEngineShaders();
        loadShaders(files::dataPath(folders.shaders));
        loadUiTextures(files::dataPath(folders.uiTextures));
        if (failedFiles > 0) log::warn("{} asset file(s) failed to load, see the errors above", failedFiles);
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
        loadEngineShaders();
        loadShaders(files::dataPath(folders.shaders));
        reloadingShaders = false;
        log::info("Shaders reloaded{}", failedFiles > before ? " (some failed, see above)" : "");
    }

    void AssetManager::loadEngineShaders() {
        if (!sf::Shader::isAvailable()) return; // said by loadShaders
        constexpr std::string_view folder = "Graphics/shaders/";
        std::map<std::string, ShaderSources> programs; // sorted for stable logs
        for (const auto& file : builtInFiles()) {
            if (!file.name.starts_with(folder)) continue;
            const std::filesystem::path path(file.name);
            if (!isShaderStage(path)) continue;
            auto text = engineFile(file.name).value_or(std::string{});
            auto& stages = programs[std::string(EngineShaders) + "/" + path.stem().string()];
            const auto extension = path.extension();
            if (extension == ".vert") stages.vertex = std::move(text);
            else if (extension == ".geom") stages.geometry = std::move(text);
            else stages.fragment = std::move(text);
        }
        for (const auto& [name, sources] : programs) {
            // the engine has it even when it fails to compile, so a game file may still replace it
            engineShaders.insert(name);
            (void)loadShader(name, sources, true);
        }
    }

    void AssetManager::loadShaders(const std::filesystem::path& folder) {
        if (!sf::Shader::isAvailable()) {
            log::warn("Shaders are not supported by this GPU/driver; post-processing is off");
            return;
        }
        if (!std::filesystem::is_directory(folder)) return;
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
        const auto text = [](const std::filesystem::path& file) {
            return file.empty() ? std::string{} : files::readTextFile(file, "shader");
        };
        for (const auto& [key, stages] : programs) {
            // its file name without the extension, wherever it is under the folder; one in
            // the folder's engine/ subfolder is "engine/<name>" and replaces the engine's
            const bool forEngine = key.lexically_relative(folder).parent_path() == EngineShaders;
            const auto name = forEngine ? std::string(EngineShaders) + "/" + key.filename().string() : key.filename().string();
            if (forEngine && !engineShaders.contains(name)) {
                ++failedFiles;
                log::error("shader '{}' in {}: the engine has no program of that name to replace", name, folder.string());
                continue;
            }
            ShaderSources sources;
            try {
                sources = {text(stages.vertex), text(stages.geometry), text(stages.fragment)};
            } catch (const std::exception& error) {
                ++failedFiles;
                log::error("shader '{}': {}", name, error.what());
                continue;
            }
            if (loadShader(name, sources, reloadingShaders || forEngine) && forEngine && !reloadingShaders) {
                log::info("shader '{}' from {} replaces the engine's", name, folder.string());
            }
        }
    }

    bool AssetManager::loadShader(const std::string& name, const ShaderSources& sources, const bool replace) {
        const auto& [vertex, geometry, fragment] = sources;
        sf::Shader shader;
        bool loaded = false;
        if (!vertex.empty() && !geometry.empty() && !fragment.empty()) {
            loaded = shader.loadFromMemory(vertex, geometry, fragment);
        } else if (!vertex.empty() && !fragment.empty()) {
            loaded = shader.loadFromMemory(vertex, fragment);
        } else if (geometry.empty() && (!vertex.empty() || !fragment.empty())) {
            loaded = vertex.empty() ? shader.loadFromMemory(fragment, sf::Shader::Type::Fragment)
                                    : shader.loadFromMemory(vertex, sf::Shader::Type::Vertex);
        } else {
            ++failedFiles;
            log::error("shader '{}': a geometry stage needs a .vert and a .frag next to it", name);
            return false;
        }
        if (!loaded) {
            // SFML has already printed the compiler's message
            ++failedFiles;
            log::error("shader '{}' failed to compile or link, see the GL log above", name);
            return false;
        }
        if (const auto found = shaderMap.find(name); found != shaderMap.end()) {
            // a reload (or a game file in place of the engine's) replaces the program
            // inside the same object, so everyone holding a pointer to it gets the new one
            if (replace) {
                found->second = std::move(shader);
                rememberUniforms(found->second);
            } else {
                log::warn("two shaders are named '{}'; the second one is ignored", name);
            }
            return true;
        }
        rememberUniforms(shaderMap.emplace(name, std::move(shader)).first->second);
        return true;
    }

    void AssetManager::rememberUniforms(const sf::Shader& shader) {
        // assigned in place: effects keep pointers to it across a reload (F5)
        auto table = graphics::UniformTable::read(shader);
        shaderUniforms.insert_or_assign(&shader, table ? std::move(*table) : graphics::UniformTable::unknown());
    }

    graphics::UniformTable* AssetManager::uniformsOf(const sf::Shader* shader) {
        const auto found = shaderUniforms.find(shader);
        return found == shaderUniforms.end() ? nullptr : &found->second;
    }

    const sf::Texture* AssetManager::normalMapFor(const std::string& sheetName, const std::filesystem::path& folder,
                                                  const sf::Texture& sheet, const files::json::Reader& sprite) {
        const auto* setting = sprite.find("normal_map");
        if (setting && setting->is_bool()) {
            if (setting->as_bool()) sprite.fail("'normal_map' must be a file name or false");
            return nullptr;
        }
        if (const auto found = normalMapMap.find(sheetName); found != normalMapMap.end()) return &found->second;

        // a named file, else <sheet>_n.png, else one made from the sheet
        const auto file = setting ? folder / (sprite.required<std::string>("normal_map") + ".png")
                                  : folder / (sheetName + "_n.png");
        sf::Texture normals;
        if (std::filesystem::is_regular_file(file)) {
            if (!normals.loadFromFile(file)) throw std::runtime_error("failed to load normal map " + file.string());
            if (normals.getSize() != sheet.getSize()) {
                log::warn("normal map {} is not the size of its sheet; it may not line up", file.string());
            }
        } else {
            if (setting) throw std::runtime_error("normal map " + file.string() + " does not exist");
            if (!normals.loadFromImage(makeNormalMap(sheet.copyToImage()))) {
                throw std::runtime_error("failed to make a normal map for " + sheetName);
            }
        }
        return &normalMapMap.emplace(sheetName, std::move(normals)).first->second;
    }

    const sf::Texture& AssetManager::textureFor(const std::string& sheetName, const std::filesystem::path& file) {
        if (const auto found = textureMap.find(sheetName); found != textureMap.end()) return found->second;
        sf::Texture texture;
        if (!texture.loadFromFile(file)) throw std::runtime_error("failed to load texture " + file.string());
        return textureMap.emplace(sheetName, std::move(texture)).first->second;
    }

    void AssetManager::loadSpriteSheet(const std::filesystem::path& path) {
        const auto json = files::json::parse(files::readTextFile(path, "file"), path.string());
        if (!json.is_array()) return; // not a sprite sheet config (e.g. an entity definition)

        for (const auto& entry : json.as_array()) {
            if (!entry.is_object()) throw std::runtime_error("each sprite entry must be an object");
            const files::json::Reader sprite(entry.as_object(), path.string());
            const auto name = sprite.required<std::string>("name");
            const auto sheetName = sprite.get("texture", name);
            const auto& texture = textureFor(sheetName, path.parent_path() / (sheetName + ".png"));
            const sf::IntRect frame({0, 0}, {sprite.required<int>("width"), sprite.required<int>("height")});

            graphics::AnimatedSprite animated(
                texture, frame, sprite.required<int>("number_of_sprites"),
                sprite.optional<std::vector<int>>("order_of_sprites"),
                sprite.get("frame_duration", 0.1f), sprite.get("loop", true));
            animated.normalMap = normalMapFor(sheetName, path.parent_path(), texture, sprite);
            animated.normalDepth = sprite.nonNegative("normal_depth", 1.f);
            // once per sheet (its sprites share it), or again when this one brings the normal map
            if (!fineMap.contains(&texture) || (animated.normalMap && !fineMap.contains(animated.normalMap))) {
                makeFine(texture, texture.copyToImage(), animated.normalMap);
            }
            spriteMap.try_emplace(name, std::move(animated));
        }
    }

    const graphics::AnimatedSprite& AssetManager::addSprite(const std::string& name, const sf::Image& image,
                                                            const bool normalMap) {
        const auto size = image.getSize();
        if (size.x == 0 || size.y == 0) throw std::runtime_error("sprite '" + name + "' has an empty image");
        if (!drawnSprites.contains(name) && (spriteMap.contains(name) || textureMap.contains(name))) {
            throw std::runtime_error("'" + name + "' is already a sprite or texture from a file; pick another name");
        }
        drawnSprites.insert(name);

        auto& texture = textureMap[name];
        if (!texture.loadFromImage(image)) throw std::runtime_error("failed to make a texture for sprite '" + name + "'");
        const sf::Texture* normals = nullptr;
        if (normalMap) {
            auto& made = normalMapMap[name];
            if (!made.loadFromImage(makeNormalMap(image))) {
                throw std::runtime_error("failed to make a normal map for sprite '" + name + "'");
            }
            normals = &made;
        }
        makeFine(texture, image, normals);
        graphics::AnimatedSprite sprite(texture, sf::IntRect({0, 0}, sf::Vector2i(size)), 1, std::nullopt);
        sprite.normalMap = normals;
        if (const auto found = spriteMap.find(name); found != spriteMap.end()) {
            found->second = std::move(sprite);
            return found->second;
        }
        return spriteMap.emplace(name, std::move(sprite)).first->second;
    }

    void AssetManager::makeFine(const sf::Texture& texture, const sf::Image& image, const sf::Texture* normals) {
        const sf::Vector2u size = image.getSize();
        const sf::Vector2u fineSize = size * FineScale;
        const auto drop = [&] {
            fineMap.erase(&texture);
            if (normals) fineMap.erase(normals);
        };
        if (size.x == 0 || size.y == 0 || std::max(fineSize.x, fineSize.y) > sf::Texture::getMaximumSize()) {
            drop();
            return;
        }
        const auto fine = scale2xThrice(image);
        if (!fineMap[&texture].loadFromImage(fineCopy(image, fine, fineSize))) {
            log::warn("could not make the {}x{} RotSprite copy of a sprite; it turns without it", fineSize.x, fineSize.y);
            drop();
            return;
        }
        if (!normals) return;
        const sf::Image normalImage = normals->copyToImage();
        if (normalImage.getSize() != size || !fineMap[normals].loadFromImage(fineCopy(normalImage, fine, fineSize))) {
            fineMap.erase(normals);
        }
    }

    const sf::Texture* AssetManager::fineTexture(const sf::Texture& texture) const {
        const auto found = fineMap.find(&texture);
        return found == fineMap.end() ? nullptr : &found->second;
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
