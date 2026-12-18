#include "engine/Graphics/RenderPipeline.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/Sprite.hpp>

#include "engine/Assets/AssetManager.h"
#include "engine/Core/Log.h"
#include "engine/Core/Math.h"

namespace ms::engine::graphics {
    namespace {
        // how much each blur size adds, tightest first (tuned on captures, see F3)
        constexpr std::array<float, 5> BloomWeights{1.f, 0.67f, 0.4f, 0.27f, 0.17f};
        // bloom per unit of Settings::bloomIntensity
        constexpr float BloomScale = 1.26f;

        // Draws all of `source` stretched over all of `target`, through `shader`.
        void blit(const sf::Texture& source, sf::RenderTarget& target, const sf::Shader* shader,
                  const sf::BlendMode& blend) {
            const sf::Vector2f targetSize(target.getSize());
            const sf::Vector2f sourceSize(source.getSize());
            sf::Sprite sprite(source);
            sprite.setScale({targetSize.x / sourceSize.x, targetSize.y / sourceSize.y});
            sf::RenderStates states;
            states.shader = shader;
            states.blendMode = blend;
            const sf::View previous = target.getView();
            target.setView(core::pixelView(targetSize));
            target.draw(sprite, states);
            target.setView(previous);
        }

        sf::Vector2f texelOf(const sf::Texture& texture) {
            const sf::Vector2f textureSize(texture.getSize());
            return {1.f / textureSize.x, 1.f / textureSize.y};
        }

        // smooth = read with bilinear filtering; the pixel grid's own pixels are read whole
        bool makeTarget(sf::RenderTexture& target, const sf::Vector2u targetSize, const char* name,
                        const bool smooth = true) {
            if (!target.resize(targetSize)) {
                log::error("could not create the {} render target ({}x{})", name, targetSize.x, targetSize.y);
                return false;
            }
            target.setSmooth(smooth);
            return true;
        }

        // the grid for a window `windowSize` wide: a pixelSize-th of it, plus a pixel on
        // each side for the slide, rounded up to even so the grid's centre is a pixel edge
        unsigned gridCells(const unsigned window, const unsigned pixelSize) {
            const unsigned cells = (window + pixelSize - 1) / pixelSize + 2;
            return cells + cells % 2;
        }

        std::uint8_t channel(const float value) {
            return static_cast<std::uint8_t>(std::clamp(value, 0.f, 1.f) * 255.f + 0.5f);
        }

        sf::Color scaled(const sf::Color color, const float factor) {
            return {channel(color.r / 255.f * factor), channel(color.g / 255.f * factor),
                    channel(color.b / 255.f * factor), 255};
        }

        // the light where no light reaches (the ambient colour times its level, or plain
        // white with lighting off), in the light buffer's 8-bit steps like the lights
        // themselves; the composite adds it to the buffer
        sf::Vector3f ambientLevel(const RenderPipeline::Settings& settings) {
            const float ambient = settings.lighting ? std::max(settings.ambient, 0.f) : 1.f;
            const sf::Color stored = scaled(settings.ambientColor, ambient / RenderPipeline::LightHeadroom);
            return sf::Vector3f(stored.r, stored.g, stored.b) * (RenderPipeline::LightHeadroom / 255.f);
        }
    }

    void RenderPipeline::init(assets::AssetManager& assets) {
        const auto find = [&assets](const std::string_view name) {
            sf::Shader* shader = assets.findShader(name);
            return Program{shader, assets.uniformsOf(shader)};
        };
        // the engine's own (engine/Assets/EngineFiles.h), unless the game replaced one
        bloomDown = find("engine/bloom_down");
        bloomUp = find("engine/bloom_up");
        composite = find("engine/composite");
        lightShader = find("engine/light");
        normalShader = find("engine/normal_encode");
        if (!bloomDown.shader || !bloomUp.shader || !composite.shader || !lightShader.shader) {
            bloomDown = bloomUp = composite = lightShader = Program{};
            log::warn("the render pipeline's shaders failed to load (the engine's, or a game file replacing one); bloom and lighting are off");
        }
        if (!normalShader.shader) log::warn("no engine/normal_encode shader; normal maps are off");
    }

    bool RenderPipeline::resize(const sf::Vector2u newSize, const sf::Vector2u newGridSize) {
        if (newSize == size && newGridSize == gridSize) return true;
        size = {};
        gridSize = {};
        if (!makeTarget(sceneTarget, newSize, "scene") || !makeTarget(objectTarget, newGridSize, "objects", false) ||
            !makeTarget(emissiveTarget, newGridSize, "emissive") ||
            !makeTarget(normalTarget, newGridSize, "normal", false)) {
            return false;
        }
        for (auto& target : postTargets) {
            if (!makeTarget(target, newSize, "post")) return false;
        }
        sf::Vector2u levelSize = newSize;
        for (std::size_t i = 0; i < BloomLevels; ++i) {
            levelSize = {std::max(1u, levelSize.x / 2), std::max(1u, levelSize.y / 2)};
            if (!makeTarget(bloomChain[i], levelSize, "bloom")) return false;
            if (i < upChain.size() && !makeTarget(upChain[i], levelSize, "bloom")) return false;
        }
        size = newSize;
        gridSize = newGridSize;
        fullResolutionLights = !usingNormals(); // forces resizeLights to make it
        return resizeLights();
    }

    bool RenderPipeline::resizeLights() {
        // per-pixel normal shading needs every grid pixel; plain soft circles don't
        const bool full = usingNormals();
        if (full == fullResolutionLights && lightTarget.getSize().x > 0) return true;
        const sf::Vector2u lightSize =
            full ? gridSize : sf::Vector2u{std::max(1u, gridSize.x / 2), std::max(1u, gridSize.y / 2)};
        if (!makeTarget(lightTarget, lightSize, "light")) return false;
        fullResolutionLights = full;
        return true;
    }

    bool RenderPipeline::begin(const sf::Vector2u windowSize, const sf::View& camera) {
        lightBatch.clear();
        if (windowSize.x == 0 || windowSize.y == 0) return false;
        const unsigned pixelSize = static_cast<unsigned>(std::clamp(settings.pixelSize, 1, 8));
        const sf::Vector2u cells{gridCells(windowSize.x, pixelSize), gridCells(windowSize.y, pixelSize)};
        if (!resize(windowSize, cells) || !resizeLights()) return false;
        cameraView = camera;

        // The grid: one of its pixels is pixelSize screen pixels, in world units. Its
        // centre snaps to a whole grid pixel, so its pixels stay put in the world, and
        // the composite slides it by what the snapping took off.
        const sf::Vector2f viewSize = camera.getSize();
        const float unit = viewSize.x / static_cast<float>(windowSize.x) * static_cast<float>(pixelSize);
        const sf::Vector2f center = camera.getCenter();
        const sf::Vector2f snapped{std::round(center.x / unit) * unit, std::round(center.y / unit) * unit};
        const sf::Vector2f span{static_cast<float>(cells.x) * unit, static_cast<float>(cells.y) * unit};
        gridView = sf::View(snapped, span);
        // screen uv -> grid uv, both with y counted from the bottom (render textures are
        // stored upside down): x from the left edges, y from the bottom edges
        const float cameraLeft = center.x - viewSize.x / 2.f;
        const float cameraBottom = center.y + viewSize.y / 2.f;
        const float gridLeft = snapped.x - span.x / 2.f;
        const float gridBottom = snapped.y + span.y / 2.f;
        gridMap = {viewSize.x / span.x, viewSize.y / span.y, (cameraLeft - gridLeft) / span.x,
                   (gridBottom - cameraBottom) / span.y};

        sceneTarget.setView(camera);
        objectTarget.setView(gridView);
        emissiveTarget.setView(gridView);
        normalTarget.setView(gridView);
        // alpha 0 marks empty space: the composite lights objects fully and the
        // background only through Settings::backgroundLight and scatter
        const sf::Color background = settings.backgroundColor;
        sceneTarget.clear(sf::Color(background.r, background.g, background.b, 0));
        objectTarget.clear(sf::Color::Transparent);
        emissiveTarget.clear(sf::Color::Transparent);
        emissiveDrawn = false;
        // alpha 0 = no normal here. The buffer holds each normal times its coverage
        // (premultiplied, over transparent), and readers fill the rest in with a flat
        // one: an all-zero clear is far cheaper than any other colour on some GPUs
        normalTarget.clear(sf::Color::Transparent);
        return true;
    }

    const sf::Texture& RenderPipeline::snapshotScene(const sf::FloatRect& area) {
        // the post targets are free until present() runs the screen effects through them;
        // two in turn, so the copy just handed out isn't overwritten by the next one
        sceneTarget.display();
        auto& copy = postTargets[nextSnapshot];
        nextSnapshot = 1 - nextSnapshot;
        // only the area, in whole pixels: a copy of the whole screen for each lens took
        // 3.5-5.5 ms on an integrated GPU, the area alone 1.3-2
        const sf::Vector2f screen(size);
        const sf::Vector2f low{std::clamp(std::floor(area.position.x), 0.f, screen.x),
                               std::clamp(std::floor(area.position.y), 0.f, screen.y)};
        const sf::Vector2f high{std::clamp(std::ceil(area.position.x + area.size.x), 0.f, screen.x),
                                std::clamp(std::ceil(area.position.y + area.size.y), 0.f, screen.y)};
        if (high.x > low.x && high.y > low.y) {
            sf::Sprite part(sceneTarget.getTexture(),
                            sf::IntRect(sf::Vector2i(low), sf::Vector2i(high - low)));
            part.setPosition(low);
            sf::RenderStates states;
            states.blendMode = sf::BlendNone;
            copy.setView(core::pixelView(screen));
            copy.draw(part, states);
        }
        copy.display();
        return copy.getTexture();
    }

    void RenderPipeline::addLight(const sf::Vector2f position, const float radius, const sf::Color color,
                                  const float intensity) {
        if (radius <= 0.f || intensity <= 0.f) return;
        // a square around the light; the corners' texture coordinates run -1..1 so
        // light.frag can tell how far from the centre each pixel is
        const sf::Color vertexColor = scaled(color, intensity / LightHeadroom);
        const sf::Vector2f corners[4] = {{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}};
        constexpr int order[6] = {0, 1, 2, 0, 2, 3};
        for (const int index : order) {
            lightBatch.append(sf::Vertex{position + corners[index] * radius, vertexColor, corners[index]});
        }
    }

    void RenderPipeline::update(const float deltaTime) {
        clock += deltaTime;
        for (auto& effect : screenEffects) effect.elapsed += deltaTime;
        std::erase_if(screenEffects, [](const ShaderEffect& effect) { return effect.finished(); });
    }

    int RenderPipeline::addScreenEffect(ShaderEffect effect) {
        // settings.screenEffects is checked by whoever triggers effects (actions, Lua);
        // the look's own post chain always runs
        if (!effect.shader) return 0;
        if (screenEffects.size() >= std::max<std::size_t>(maxScreenEffects, 1)) {
            // the oldest timed effect makes room; permanent ones (the look) stay
            const auto oldest = std::ranges::find_if(screenEffects, [](const ShaderEffect& e) { return e.duration > 0.f; });
            screenEffects.erase(oldest != screenEffects.end() ? oldest : screenEffects.begin());
        }
        effect.id = nextEffectId++;
        effect.elapsed = 0.f;
        screenEffects.push_back(std::move(effect));
        return screenEffects.back().id;
    }

    ShaderEffect* RenderPipeline::findScreenEffect(const std::string_view shaderName) {
        for (auto& effect : screenEffects) {
            if (effect.name == shaderName) return &effect;
        }
        return nullptr;
    }

    bool RenderPipeline::setScreenUniform(const int id, const std::string& uniform, UniformValue value) {
        for (auto& effect : screenEffects) {
            if (effect.id != id) continue;
            effect.setUniform(uniform, std::move(value));
            return true;
        }
        return false;
    }

    bool RenderPipeline::removeScreenEffect(const int id) {
        return std::erase_if(screenEffects, [id](const ShaderEffect& effect) { return effect.id == id; }) > 0;
    }

    void RenderPipeline::drawLights() {
        // only the lights: the composite adds the ambient level (ambientLevel()), so the
        // clear is to zero, which some GPUs do far faster than any other colour
        lightTarget.clear(sf::Color::Transparent);
        if (settings.lighting && lightBatch.getVertexCount() > 0) {
            lightTarget.setView(gridView);
            lightShader.set("normals", normalTarget.getTexture());
            lightShader.set("resolution", sf::Vector2f(lightTarget.getSize()));
            lightShader.set("normalStrength", usingNormals() ? std::clamp(settings.normalStrength, 0.f, 2.f) : 0.f);
            lightShader.set("lightHeight", std::max(settings.lightHeight, 0.05f));
            sf::RenderStates states;
            states.shader = lightShader.shader;
            states.blendMode = sf::BlendAdd;
            lightTarget.draw(lightBatch, states);
        }
        lightTarget.display();
    }

    void RenderPipeline::blurEmissive() {
        // down: emissive -> 1/2 -> 1/4 -> ... each a 5-tap average of the level above
        const sf::Texture* source = &emissiveTarget.getTexture();
        for (auto& level : bloomChain) {
            // the blit covers the whole level, so it needs no clear
            bloomDown.set("source", sf::Shader::CurrentTexture);
            bloomDown.set("texel", texelOf(*source));
            blit(*source, level, bloomDown.shader, sf::BlendNone);
            level.display();
            source = &level.getTexture();
        }
        // up: upChain[i] = level i * its weight + the blurred upChain[i + 1] (or, at
        // the bottom, the smallest level * its weight), so upChain[0] ends up holding
        // every blur radius at once
        static_assert(BloomWeights.size() == BloomLevels);
        for (std::size_t i = BloomLevels - 1; i-- > 0;) {
            const bool bottom = i + 1 == BloomLevels - 1;
            const sf::Texture& smaller = bottom ? bloomChain[i + 1].getTexture() : upChain[i + 1].getTexture();
            bloomUp.set("source", sf::Shader::CurrentTexture);
            bloomUp.set("smaller", smaller);
            bloomUp.set("texel", texelOf(smaller));
            bloomUp.set("weight", BloomWeights[i]);
            bloomUp.set("smallerWeight", bottom ? BloomWeights[i + 1] : 1.f);
            blit(bloomChain[i].getTexture(), upChain[i], bloomUp.shader, sf::BlendNone);
            upChain[i].display();
        }
    }

    void RenderPipeline::runScreenEffects(sf::RenderTarget& window) {
        // postTargets[0] already holds the composite
        const sf::Vector2f screen(size);
        const sf::Vector2f viewSize = cameraView.getSize();
        const sf::Vector2f viewTopLeft = cameraView.getCenter() - viewSize / 2.f;
        std::size_t current = 0;
        // timed effects (shockwaves, flashes) first, then the permanent ones (the look's
        // colour grading, ...), so grading applies to everything
        std::vector<const ShaderEffect*> order;
        for (const auto& effect : screenEffects) {
            if (effect.shader && effect.duration > 0.f) order.push_back(&effect);
        }
        for (const auto& effect : screenEffects) {
            if (effect.shader && effect.duration <= 0.f) order.push_back(&effect);
        }
        for (std::size_t i = 0; i < order.size(); ++i) {
            const auto& effect = *order[i];
            // where it happened, as gl_TexCoord sees it: 0..1 across, y counted from
            // the bottom (render textures are stored upside down)
            sf::Vector2f center{0.5f, 0.5f};
            if (effect.worldCenter) {
                const sf::Vector2f relative = *effect.worldCenter - viewTopLeft;
                center = {relative.x / viewSize.x, 1.f - relative.y / viewSize.y};
            }
            effect.apply(clock);
            effect.setIfUsed("resolution", screen);
            effect.setIfUsed("center", center);
            // the last one draws onto the window itself, which saves a full-screen copy
            if (i + 1 == order.size()) {
                blit(postTargets[current].getTexture(), window, effect.shader, sf::BlendNone);
                return;
            }
            auto& next = postTargets[1 - current];
            blit(postTargets[current].getTexture(), next, effect.shader, sf::BlendNone);
            next.display();
            current = 1 - current;
        }
        blit(postTargets[current].getTexture(), window, nullptr, sf::BlendNone);
    }

    void RenderPipeline::drawObjectsOver(sf::RenderTarget& target) {
        // the grid laid over the camera's view, each grid pixel a square (not smoothed)
        sf::Sprite grid(objectTarget.getTexture());
        const sf::Vector2f span = gridView.getSize();
        grid.setPosition(gridView.getCenter() - span / 2.f);
        grid.setScale({span.x / static_cast<float>(gridSize.x), span.y / static_cast<float>(gridSize.y)});
        sf::RenderStates states;
        // the objects are premultiplied (drawn over transparent)
        states.blendMode = sf::BlendMode(sf::BlendMode::Factor::One, sf::BlendMode::Factor::OneMinusSrcAlpha);
        const sf::View previous = target.getView();
        target.setView(cameraView);
        target.draw(grid, states);
        target.setView(previous);
    }

    void RenderPipeline::present(sf::RenderTarget& window) {
        if (size.x == 0) return;
        sceneTarget.display();
        objectTarget.display();
        emissiveTarget.display();
        normalTarget.display();

        if (!composite.shader) {
            blit(sceneTarget.getTexture(), window, nullptr, sf::BlendNone);
            drawObjectsOver(window);
            return;
        }

        drawLights();
        // nothing drawn into emissive() means nothing to bloom (the buffer is clear)
        const bool bloomOn = settings.bloom && settings.bloomIntensity > 0.f && emissiveDrawn;
        if (bloomOn || view == DebugView::Bloom) blurEmissive();

        const float bloomStrength =
            bloomOn || view == DebugView::Bloom ? std::max(settings.bloomIntensity, 0.f) * BloomScale : 0.f;
        const float ambient = settings.lighting ? std::max(settings.ambient, 0.f) : 1.f;
        const sf::Color tint = settings.ambientColor;
        composite.set("scene", sf::Shader::CurrentTexture);
        composite.set("objects", objectTarget.getTexture());
        composite.set("gridMap", gridMap);
        composite.set("gridSize", sf::Vector2f(gridSize));
        composite.set("emissive", emissiveTarget.getTexture());
        composite.set("bloom", upChain.front().getTexture());
        composite.set("light", lightTarget.getTexture());
        composite.set("headroom", GlowHeadroom);
        composite.set("lightHeadroom", LightHeadroom);
        composite.set("ambient", sf::Vector3f(tint.r / 255.f * ambient, tint.g / 255.f * ambient, tint.b / 255.f * ambient));
        composite.set("ambientLevel", ambientLevel(settings));
        composite.set("scatter", settings.lighting ? std::max(settings.scatter, 0.f) : 0.f);
        composite.set("backgroundLight", std::clamp(settings.backgroundLight, 0.f, 1.f));
        composite.set("emissiveStrength", settings.emissiveStrength);
        composite.set("bloomStrength", bloomStrength);
        composite.set("vignette", settings.vignette);
        composite.set("view", static_cast<int>(view));
        composite.set("contrast", settings.contrast);
        composite.set("saturation", settings.saturation);
        composite.set("brightness", settings.brightness);
        composite.set("tint", settings.tint);
        // the sun: a direction towards it (y down, z out of the screen) and its colour
        const float sunRadians = settings.sunAngle * 3.14159265f / 180.f;
        const sf::Vector3f towardsSun(std::cos(sunRadians), std::sin(sunRadians), std::max(settings.sunHeight, 0.f));
        const float sunLength = std::sqrt(towardsSun.x * towardsSun.x + towardsSun.y * towardsSun.y +
                                          towardsSun.z * towardsSun.z);
        const float sun = usingNormals() ? std::max(settings.sunIntensity, 0.f) : 0.f;
        const sf::Color sunTint = settings.sunColor;
        composite.set("normals", normalTarget.getTexture());
        composite.set("normalStrength", usingNormals() ? std::clamp(settings.normalStrength, 0.f, 2.f) : 0.f);
        composite.set("sunDirection", towardsSun / std::max(sunLength, 0.0001f));
        composite.set("sunColor", sf::Vector3f(sunTint.r / 255.f * sun, sunTint.g / 255.f * sun, sunTint.b / 255.f * sun));

        // screen effects only apply to the finished picture, not to the debug views
        if (screenEffects.empty() || view != DebugView::Final) {
            blit(sceneTarget.getTexture(), window, composite.shader, sf::BlendNone);
            return;
        }
        blit(sceneTarget.getTexture(), postTargets[0], composite.shader, sf::BlendNone);
        postTargets[0].display();
        runScreenEffects(window);
    }

    void RenderPipeline::cycleDebugView() {
        view = static_cast<DebugView>((static_cast<int>(view) + 1) % static_cast<int>(DebugView::Count));
        constexpr const char* names[] = {"final", "scene only", "emissive buffer", "bloom only", "light buffer",
                                         "normal buffer"};
        log::info("render view: {}", names[static_cast<int>(view)]);
    }
}
