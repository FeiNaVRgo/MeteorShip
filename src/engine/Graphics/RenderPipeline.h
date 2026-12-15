#ifndef METEORSHIP_RENDERPIPELINE_H
#define METEORSHIP_RENDERPIPELINE_H

// The world is drawn off screen and then combined onto the window:
//
//   scene    <- space itself, at full resolution: the starfield and the lenses that
//               bend it. Its alpha stays 0, which marks empty space
//   objects  <- ships, bullets, rocks, effects, health bars: everything else, on the
//               pixel grid (below), premultiplied, transparent where nothing is
//   emissive <- a second copy of whatever glows (bullets, explosions, hit flashes),
//               drawn additively, so it is also the bloom's input. It holds glow / 4
//               (GlowHeadroom), so a tiny bullet can glow up to 4x brighter than its
//               sprite without the 8-bit buffer clipping
//   normals  <- which way each lit sprite's surface faces (its normal map, or one made
//               from its shape), turned with the entity, times its coverage (alpha);
//               zero where nothing was drawn, which readers take as flat
//   light    <- every point light (graphics::Light), drawn as one batch of soft
//               circles, also stored / 4; the composite adds the ambient level. With
//               normal maps each light shades surfaces by the direction it hits them from
//   bloom    <- the emissive buffer blurred down a chain of half-size targets and back
//               up again (dual-filter blur), which gives wide, soft glows cheaply. The
//               tight levels weigh more than the wide ones, so small things get a
//               visible halo and big explosions don't wash the screen out. Skipped on a
//               frame where nothing was drawn into emissive()
//   window   <- composite.frag: (objects over scene) * (light + sun) + emissive +
//               bloom, a light vignette and the look's colour grading, then every
//               running screen effect (shockwave, ...) in turn, the last one straight
//               onto the window
//
// Every full-screen pass costs: on an integrated GPU (Intel UHD 630, 1920x1008) each
// one that reads a buffer drawn earlier in the frame took 2-5 ms, so passes are
// merged where the picture allows (the grading is part of the composite, the last
// screen effect draws onto the window) and buffers are cleared to zero, which those
// GPUs clear almost for free.
//
// The pixel grid: objects, emissive, normals, light and bloom are drawn at 1 /
// Settings::pixelSize of the window's resolution, through pixelCamera(): the camera
// with its centre snapped to the grid, so the grid's pixels stay put in the world.
// The composite reads them one grid pixel at a time (nearest, never blended between
// pixels), so a turned sprite is redrawn on the grid instead of showing turned
// pixels (for sprites drawn at scale pixelSize; scaled-up ones still show bigger
// pixels). It slides the grid by whatever the snapping left over, so the camera still
// moves smoothly. Sprites give the grid their RotSprite copy
// (AssetManager::fineTexture) to read from.
//
// Settings holds both the art direction (assets/effects/look.json) and the player's
// choices (the graphics settings page, settings.json); Game::applyGraphicsSettings
// merges them. Lua can change any of it live through game.render.
//
// The UI (Nuklear, offscreen indicators) is drawn onto the window afterwards, so it
// is never blurred. Shaders come from assets/shaders. If the post shaders are missing
// or the GPU can't run shaders, present() just copies the scene. See SHADERS.md.

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/View.hpp>

#include "engine/Graphics/ShaderEffect.h"

namespace ms::engine::assets {
    class AssetManager;
}

namespace ms::engine::graphics {
    class RenderPipeline {
    public:
        // what present() puts on screen; F2 in the main scene cycles through them
        enum class DebugView { Final, Scene, Emissive, Bloom, Light, Normals, Count };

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
            sf::Color backgroundColor = sf::Color::Black; // empty space

            // normal maps: sprites shaded by the direction light reaches them from
            bool normalMaps = true;
            float normalStrength = 1.f;    // 0 = flat, 1 = as authored, up to 2
            float lightHeight = 0.45f;     // how far above the plane point lights sit (x radius)
            // a soft key light from one direction, so shapes read even with no lights near
            sf::Color sunColor{255, 240, 220};
            float sunIntensity = 0.35f;
            float sunAngle = 225.f;        // degrees it comes from: 0 right, 90 below, 225 top-left
            float sunHeight = 0.8f;        // 0 = grazing, higher = from overhead

            bool screenEffects = true;     // shockwaves, flashes, ... from actions and Lua

            // colour grading of the finished picture (look.json's "grade"), done by the
            // composite before any screen effect
            float contrast = 1.f;          // 1 = unchanged
            float saturation = 1.f;        // 1 = unchanged, 0 = grey
            float brightness = 0.f;        // added
            sf::Vector3f tint{1.f, 1.f, 1.f}; // multiplied

            // How many screen pixels wide one grid pixel is (1..8). A sprite at scale
            // pixelSize shows each of its pixels as exactly one grid pixel. 1 = the
            // grid is the screen's own pixels.
            int pixelSize = 1;
        };

        Settings settings;

        // looks up the post-processing shaders; call after the assets are loaded
        void init(assets::AssetManager& assets);

        // Sizes the targets to `size` (the pixel grid's to a pixelSize-th of it), clears
        // them (the scene to settings.backgroundColor, the objects and emissive buffer to
        // transparent, the normals to flat, the lights), and gives the scene the camera
        // and the rest pixelCamera(). False when the window has no area (minimised);
        // draw nothing then.
        bool begin(sf::Vector2u size, const sf::View& camera);

        // space itself, full resolution, through camera(); keep its alpha at 0
        [[nodiscard]] sf::RenderTarget& scene() { return sceneTarget; }
        // everything that isn't space, on the pixel grid, through pixelCamera()
        [[nodiscard]] sf::RenderTarget& objects() { return objectTarget; }
        // What glows. Ask for it only to draw into it: a frame that never does skips the
        // bloom.
        [[nodiscard]] sf::RenderTarget& emissive() {
            emissiveDrawn = true;
            return emissiveTarget;
        }
        // where sprites write their normals; only drawn into when usingNormals()
        [[nodiscard]] sf::RenderTarget& normals() { return normalTarget; }
        [[nodiscard]] bool usingNormals() const { return normalShader.shader && settings.lighting && settings.normalMaps; }
        // draws a sprite's normal map into normals(), see normal_encode.frag; set its
        // uniforms through normalEncoderUniforms()
        [[nodiscard]] sf::Shader* normalEncoder() const { return normalShader.shader; }
        [[nodiscard]] UniformTable* normalEncoderUniforms() const { return normalShader.uniforms; }
        [[nodiscard]] const sf::View& camera() const { return cameraView; }
        // the camera snapped to the pixel grid and a grid pixel wider on each side
        [[nodiscard]] const sf::View& pixelCamera() const { return gridView; }

        // A copy of what has been drawn into the scene so far, for a shader that draws over
        // the scene while reading what lies under it (a black hole's lens bending the stars
        // behind it). Only `area` (in the scene's pixels, y down) is copied, the rest of
        // the texture is left over from before, so read inside it. Each call takes a new
        // copy; it stays valid until the next call but one, or present().
        [[nodiscard]] const sf::Texture& snapshotScene(const sf::FloatRect& area);

        // One point light for this frame, in world coordinates (LightingSystem calls it
        // for every Light in view). intensity 1 doubles the brightness at its centre.
        void addLight(sf::Vector2f position, float radius, sf::Color color, float intensity);

        // Ages the screen effects and the clock shaders see as `time`. Call once per
        // frame with the real frame time, paused or not.
        void update(float deltaTime);
        [[nodiscard]] float time() const { return clock; }

        // Runs a full-screen shader after the composite until it finishes (or for good
        // when its duration is 0). Returns an id for removeScreenEffect.
        // At most maxScreenEffects run at once; the oldest makes room.
        int addScreenEffect(ShaderEffect effect);
        bool removeScreenEffect(int id);
        // the running screen effect using this shader, if any
        [[nodiscard]] ShaderEffect* findScreenEffect(std::string_view shaderName);
        // changes a uniform of a running screen effect; false if it's no longer running
        bool setScreenUniform(int id, const std::string& uniform, UniformValue value);
        // how many screen effects may run at once (each is a full-screen pass)
        std::size_t maxScreenEffects = 8;
        void clearScreenEffects() { screenEffects.clear(); }

        // Moves the centre of every screen effect that follows an entity to where
        // positionOf(entity) says it is now; one whose entity is gone stays put.
        template<typename PositionOf>
        void followEntities(PositionOf&& positionOf) {
            for (auto& effect : screenEffects) {
                if (effect.follow == ecs::NullEntity) continue;
                if (const std::optional<sf::Vector2f> position = positionOf(effect.follow)) {
                    effect.worldCenter = *position;
                } else {
                    effect.follow = ecs::NullEntity;
                }
            }
        }
        [[nodiscard]] std::size_t screenEffectCount() const { return screenEffects.size(); }

        // Lights, blurs and combines everything and draws it over the whole of
        // `window`. The window's view is left as it was.
        void present(sf::RenderTarget& window);

        void cycleDebugView();
        [[nodiscard]] DebugView debugView() const { return view; }
        // true once init() found every shader
        [[nodiscard]] bool hasPostProcessing() const { return composite.shader != nullptr; }

    private:
        static constexpr std::size_t BloomLevels = 5;

        sf::RenderTexture sceneTarget;   // full size
        // the pixel grid: gridSize, through gridView
        sf::RenderTexture objectTarget;
        sf::RenderTexture emissiveTarget;
        sf::RenderTexture lightTarget;  // the grid's size with normal maps, else half
        sf::RenderTexture normalTarget;
        // bloomChain[i] is 1 / 2^(i+1) of the window size and holds the down pass;
        // upChain[i] is the same size and holds level i plus every smaller one, blurred
        std::array<sf::RenderTexture, BloomLevels> bloomChain;
        std::array<sf::RenderTexture, BloomLevels - 1> upChain;
        // full size; screen effects ping-pong between them
        std::array<sf::RenderTexture, 2> postTargets;
        // a post-processing shader and its uniforms (AssetManager::uniformsOf)
        struct Program {
            sf::Shader* shader = nullptr;
            UniformTable* uniforms = nullptr;

            template<typename T>
            void set(const std::string_view name, const T& value) const {
                setUniform(*shader, uniforms, name, value);
            }
        };
        Program bloomDown;
        Program bloomUp;
        Program composite;
        Program lightShader;
        Program normalShader;
        sf::Vector2u size{};
        sf::Vector2u gridSize{};
        bool fullResolutionLights = false;
        sf::View cameraView;
        sf::View gridView;
        // screen uv (0..1, y up) -> uv on the grid's targets: uv * (x, y) + (z, w)
        sf::Glsl::Vec4 gridMap{1.f, 1.f, 0.f, 0.f};
        DebugView view = DebugView::Final;
        std::size_t nextSnapshot = 0; // which of postTargets snapshotScene copies into
        bool emissiveDrawn = false;   // emissive() was asked for since begin()

        sf::VertexArray lightBatch{sf::PrimitiveType::Triangles};
        std::vector<ShaderEffect> screenEffects;
        int nextEffectId = 1;
        float clock = 0.f;

        bool resize(sf::Vector2u newSize, sf::Vector2u newGridSize);
        bool resizeLights();
        // the objects drawn over `target`, which shows camera(): the no-shader path
        void drawObjectsOver(sf::RenderTarget& target);
        void drawLights();
        void blurEmissive();
        void runScreenEffects(sf::RenderTarget& window);
    };
}

#endif //METEORSHIP_RENDERPIPELINE_H
