#ifndef METEORSHIP_RENDERPIPELINE_H
#define METEORSHIP_RENDERPIPELINE_H

// The world is drawn off screen and then combined onto the window:
//
//   scene    <- everything, as before (starfield, ships, bullets, effects)
//   emissive <- a second copy of whatever glows (bullets, explosions, hit flashes),
//               drawn additively, so it is also the bloom's input. It holds glow / 4
//               (GlowHeadroom), so a tiny bullet can glow up to 4x brighter than its
//               sprite without the 8-bit buffer clipping
//   light    <- the ambient level plus every point light (components::Light), drawn
//               as one batch of soft circles at half resolution, also stored / 4
//   bloom    <- the emissive buffer blurred down a chain of half-size targets and back
//               up again (dual-filter blur), which gives wide, soft glows cheaply. The
//               tight levels weigh more than the wide ones, so small things get a
//               visible halo and big explosions don't wash the screen out
//   window   <- composite.frag: scene * light + emissive + bloom, a light vignette,
//               then every running screen effect (shockwave, chromatic, ...) in turn
//
// The UI (Nuklear, offscreen indicators) is drawn onto the window afterwards, so it
// is never blurred. Shaders come from assets/shaders. If the post shaders are missing
// or the GPU can't run shaders, present() just copies the scene. See SHADERS.md.

#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/View.hpp>

#include "Graphics/ShaderEffect.h"

namespace ms::utility {
    class AssetManager;
}

namespace ms::graphics {
    class RenderPipeline {
    public:
        // what present() puts on screen; F2 in the main scene cycles through them
        enum class DebugView { Final, Scene, Emissive, Bloom, Light, Count };

        // Drawable::glow is stored in the emissive buffer divided by this, and the
        // composite multiplies it back; glow above it is clamped
        static constexpr float GlowHeadroom = 4.f;
        // the same for the light buffer: ambient + lights may add up to this much
        static constexpr float LightHeadroom = 4.f;

        struct Settings {
            bool bloom = true;
            float bloomIntensity = 1.f;    // 0 = no bloom; 1 = the tuned default
            float emissiveStrength = 0.5f; // how much the unblurred glow copy adds on top
            float vignette = 0.25f;        // 0 = off; how much the corners darken
            bool lighting = true;
            float ambient = 0.9f;          // brightness where no light reaches; 1 = unlit look
            sf::Color ambientColor = sf::Color::White;
            float scatter = 0.15f;         // how much a light's own colour shows on the empty background
            float backgroundLight = 0.f;   // 0..1: how much lights also brighten the background itself
        };

        Settings settings;

        // looks up the post-processing shaders; call after the assets are loaded
        void init(utility::AssetManager& assets);

        // Sizes the targets to `size`, clears them (the scene to `background`, the
        // emissive buffer to black, the lights) and gives them the camera. False when
        // the window has no area (minimised); draw nothing this frame then.
        bool begin(sf::Vector2u size, const sf::View& camera, sf::Color background);

        [[nodiscard]] sf::RenderTarget& scene() { return sceneTarget; }
        [[nodiscard]] sf::RenderTarget& emissive() { return emissiveTarget; }
        [[nodiscard]] const sf::View& camera() const { return cameraView; }

        // One point light for this frame, in world coordinates (LightingSystem calls it
        // for every Light in view). intensity 1 doubles the brightness at its centre.
        void addLight(sf::Vector2f position, float radius, sf::Color color, float intensity);

        // Ages the screen effects and the clock shaders see as `time`. Call once per
        // frame with the real frame time, paused or not.
        void update(float deltaTime);
        [[nodiscard]] float time() const { return clock; }

        // Runs a full-screen shader after the composite until it finishes (or for good
        // when its duration is 0). Returns an id for removeScreenEffect.
        // At most MaxScreenEffects run at once; the oldest makes room.
        int addScreenEffect(ShaderEffect effect);
        bool removeScreenEffect(int id);
        // the running screen effect using this shader, if any
        [[nodiscard]] ShaderEffect* findScreenEffect(std::string_view shaderName);
        static constexpr std::size_t MaxScreenEffects = 8;
        void clearScreenEffects() { screenEffects.clear(); }
        [[nodiscard]] std::size_t screenEffectCount() const { return screenEffects.size(); }

        // Lights, blurs and combines everything and draws it over the whole of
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
        sf::RenderTexture lightTarget; // half the window size
        // bloomChain[i] is 1 / 2^(i+1) of the window size and holds the down pass;
        // upChain[i] is the same size and holds level i plus every smaller one, blurred
        std::array<sf::RenderTexture, BloomLevels> bloomChain;
        std::array<sf::RenderTexture, BloomLevels - 1> upChain;
        // full size; screen effects ping-pong between them
        std::array<sf::RenderTexture, 2> postTargets;
        sf::Shader* bloomDown = nullptr;
        sf::Shader* bloomUp = nullptr;
        sf::Shader* composite = nullptr;
        sf::Shader* lightShader = nullptr;
        sf::Vector2u size{};
        sf::View cameraView;
        DebugView view = DebugView::Final;

        sf::VertexArray lightBatch{sf::PrimitiveType::Triangles};
        std::vector<ShaderEffect> screenEffects;
        int nextEffectId = 1;
        float clock = 0.f;

        bool resize(sf::Vector2u newSize);
        void drawLights();
        void blurEmissive();
        void runScreenEffects(sf::RenderTarget& window);
    };
}

#endif //METEORSHIP_RENDERPIPELINE_H
