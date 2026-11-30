#ifndef METEORSHIP_RENDERPIPELINE_H
#define METEORSHIP_RENDERPIPELINE_H

// The world is drawn off screen and then combined onto the window:
//
//   scene    <- everything, as before (starfield, ships, bullets, effects)
//   emissive <- a second copy of whatever glows (bullets, explosions, hit flashes),
//               drawn additively, so it is also the bloom's input
//   bloom    <- the emissive buffer blurred down a chain of half-size targets and back
//               up again (dual-filter blur), which gives wide, soft glows cheaply
//   window   <- composite.frag: scene + emissive + bloom, plus a light vignette
//
// The UI (Nuklear, offscreen indicators) is drawn onto the window afterwards, so it
// is never blurred. Shaders come from assets/shaders/post. If any is missing or the
// GPU can't run shaders, present() just copies the scene and the game looks as before.

#include <array>
#include <cstddef>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/View.hpp>

namespace ms::utility {
    class AssetManager;
}

namespace ms::graphics {
    class RenderPipeline {
    public:
        // what present() puts on screen; F2 in the main scene cycles through them
        enum class DebugView { Final, Scene, Emissive, Bloom, Count };

        struct Settings {
            bool bloom = true;
            float bloomIntensity = 1.f;   // 0 = no bloom; 1 = the tuned default
            float emissiveStrength = 0.35f; // how much the unblurred glow copy adds on top
            float vignette = 0.25f;         // 0 = off; how much the corners darken
        };

        Settings settings;

        // looks up the post-processing shaders; call after the assets are loaded
        void init(utility::AssetManager& assets);

        // Sizes the targets to `size`, clears them (the scene to `background`, the
        // emissive buffer to black) and gives both the camera. False when the window
        // has no area (minimised); draw nothing this frame then.
        bool begin(sf::Vector2u size, const sf::View& camera, sf::Color background);

        [[nodiscard]] sf::RenderTarget& scene() { return sceneTarget; }
        [[nodiscard]] sf::RenderTarget& emissive() { return emissiveTarget; }

        // Blurs the emissive buffer and draws the combined image over the whole of
        // `window`. The window's view is left as it was.
        void present(sf::RenderTarget& window);

        void cycleDebugView();
        [[nodiscard]] DebugView debugView() const { return view; }
        // true once init() found every shader
        [[nodiscard]] bool hasPostProcessing() const { return composite != nullptr; }

    private:
        static constexpr std::size_t BloomLevels = 5;

        sf::RenderTexture sceneTarget;
        sf::RenderTexture emissiveTarget;
        // bloomChain[i] is 1 / 2^(i+1) of the window size
        std::array<sf::RenderTexture, BloomLevels> bloomChain;
        sf::Shader* bloomDown = nullptr;
        sf::Shader* bloomUp = nullptr;
        sf::Shader* composite = nullptr;
        sf::Vector2u size{};
        DebugView view = DebugView::Final;

        bool resize(sf::Vector2u newSize);
        void blurEmissive();
    };
}

#endif //METEORSHIP_RENDERPIPELINE_H
