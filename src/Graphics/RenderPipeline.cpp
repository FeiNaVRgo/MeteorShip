#include "RenderPipeline.h"

#include <algorithm>

#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/Sprite.hpp>

#include "Utility/AssetManager.h"
#include "Utility/Log.h"
#include "Utility/Math.h"

namespace ms::graphics {
    namespace {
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
            target.setView(utility::pixelView(targetSize));
            target.draw(sprite, states);
            target.setView(previous);
        }

        sf::Vector2f texelOf(const sf::Texture& texture) {
            const sf::Vector2f textureSize(texture.getSize());
            return {1.f / textureSize.x, 1.f / textureSize.y};
        }

        bool makeTarget(sf::RenderTexture& target, const sf::Vector2u targetSize, const char* name) {
            if (!target.resize(targetSize)) {
                logging::error("could not create the {} render target ({}x{})", name, targetSize.x, targetSize.y);
                return false;
            }
            target.setSmooth(true);
            return true;
        }
    }

    void RenderPipeline::init(utility::AssetManager& assets) {
        bloomDown = assets.findShader("bloom_down");
        bloomUp = assets.findShader("bloom_up");
        composite = assets.findShader("composite");
        if (!bloomDown || !bloomUp || !composite) {
            bloomDown = bloomUp = composite = nullptr;
            logging::warn("post-processing shaders missing from assets/shaders/post; bloom is off");
        }
    }

    bool RenderPipeline::resize(const sf::Vector2u newSize) {
        if (newSize == size) return true;
        size = {};
        if (!makeTarget(sceneTarget, newSize, "scene") || !makeTarget(emissiveTarget, newSize, "emissive")) {
            return false;
        }
        sf::Vector2u levelSize = newSize;
        for (auto& level : bloomChain) {
            levelSize = {std::max(1u, levelSize.x / 2), std::max(1u, levelSize.y / 2)};
            if (!makeTarget(level, levelSize, "bloom")) return false;
        }
        size = newSize;
        return true;
    }

    bool RenderPipeline::begin(const sf::Vector2u windowSize, const sf::View& camera, const sf::Color background) {
        if (windowSize.x == 0 || windowSize.y == 0 || !resize(windowSize)) return false;
        sceneTarget.setView(camera);
        emissiveTarget.setView(camera);
        sceneTarget.clear(background);
        emissiveTarget.clear(sf::Color::Transparent);
        return true;
    }

    void RenderPipeline::blurEmissive() {
        // down: emissive -> 1/2 -> 1/4 -> ... each a 5-tap average of the level above
        const sf::Texture* source = &emissiveTarget.getTexture();
        for (auto& level : bloomChain) {
            level.clear(sf::Color::Black);
            bloomDown->setUniform("source", sf::Shader::CurrentTexture);
            bloomDown->setUniform("texel", texelOf(*source));
            blit(*source, level, bloomDown, sf::BlendNone);
            level.display();
            source = &level.getTexture();
        }
        // up: each level gets the blurred level below it added on top, so the 1/2 level
        // ends up holding every blur radius at once
        for (std::size_t i = BloomLevels - 1; i-- > 0;) {
            const sf::Texture& smaller = bloomChain[i + 1].getTexture();
            bloomUp->setUniform("source", sf::Shader::CurrentTexture);
            bloomUp->setUniform("texel", texelOf(smaller));
            blit(smaller, bloomChain[i], bloomUp, sf::BlendAdd);
            bloomChain[i].display();
        }
    }

    void RenderPipeline::present(sf::RenderTarget& window) {
        if (size.x == 0) return;
        sceneTarget.display();
        emissiveTarget.display();

        if (!composite) {
            blit(sceneTarget.getTexture(), window, nullptr, sf::BlendNone);
            return;
        }

        const bool bloomOn = settings.bloom && settings.bloomIntensity > 0.f;
        if (bloomOn || view == DebugView::Bloom) blurEmissive();

        // the 1/2 level holds the sum of all BloomLevels blurs; 0.3 per unit of
        // intensity keeps it from washing everything out
        const float bloomStrength = bloomOn || view == DebugView::Bloom ? settings.bloomIntensity * 0.3f : 0.f;
        composite->setUniform("scene", sf::Shader::CurrentTexture);
        composite->setUniform("emissive", emissiveTarget.getTexture());
        composite->setUniform("bloom", bloomChain.front().getTexture());
        composite->setUniform("emissiveStrength", settings.emissiveStrength);
        composite->setUniform("bloomStrength", bloomStrength);
        composite->setUniform("vignette", settings.vignette);
        composite->setUniform("view", static_cast<int>(view));
        blit(sceneTarget.getTexture(), window, composite, sf::BlendNone);
    }

    void RenderPipeline::cycleDebugView() {
        view = static_cast<DebugView>((static_cast<int>(view) + 1) % static_cast<int>(DebugView::Count));
        constexpr const char* names[] = {"final", "scene only", "emissive buffer", "bloom only"};
        logging::info("render view: {}", names[static_cast<int>(view)]);
    }
}
