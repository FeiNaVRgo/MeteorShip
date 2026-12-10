#include "game/Content/Look.h"

#include <algorithm>

#include <exception>
#include <vector>

#include "engine/Utility/Json.h"
#include "engine/Utility/Log.h"

namespace ms::content {
    namespace {
        using engine::utility::json::Reader;

        void readLook(const Reader& look, Look& result) {
            auto& s = result.settings;
            s.backgroundColor = parseColor(look, "background_color", s.backgroundColor);
            s.ambientColor = parseColor(look, "ambient_color", s.ambientColor);
            s.scatter = look.nonNegative("scatter", s.scatter);
            s.backgroundLight = look.nonNegative("background_light", s.backgroundLight);
            s.emissiveStrength = look.nonNegative("glow_strength", s.emissiveStrength);
            s.lightHeight = look.positive("light_height", s.lightHeight);
            s.pixelSize = std::clamp(look.get("pixel_size", s.pixelSize), 1, 8);
            if (look.has("sun")) {
                const auto sun = look.child("sun");
                s.sunColor = parseColor(sun, "color", s.sunColor);
                s.sunIntensity = sun.nonNegative("intensity", s.sunIntensity);
                s.sunAngle = sun.get("angle", s.sunAngle);
                s.sunHeight = sun.nonNegative("height", s.sunHeight);
            }
            if (look.has("grade")) {
                // the composite's colour grading (what the "grade" screen shader does)
                const auto grade = look.child("grade");
                s.contrast = grade.nonNegative("contrast", s.contrast);
                s.saturation = grade.nonNegative("saturation", s.saturation);
                s.brightness = grade.get("brightness", s.brightness);
                if (const auto* tint = grade.find("tint")) {
                    const auto parts = engine::utility::json::as<std::vector<float>>(*tint, "grade.tint", grade.where());
                    if (parts.size() != 3) grade.fail("'tint' must be [r, g, b] (1 = unchanged)");
                    s.tint = {parts[0], parts[1], parts[2]};
                }
            }
            if (look.has("scrap")) {
                const auto scrap = look.child("scrap");
                result.pickups.scrapColor = parseColor(scrap, "color", result.pickups.scrapColor);
                result.pickups.scrapGlow = std::clamp(scrap.nonNegative("glow", result.pickups.scrapGlow), 0.f, 4.f);
            }
            if (look.has("loot")) {
                result.pickups.lootGlow =
                    std::clamp(look.child("loot").nonNegative("glow", result.pickups.lootGlow), 0.f, 4.f);
            }
            if (const auto* post = look.find("post")) {
                if (!post->is_array()) look.fail("'post' must be an array of screen effects");
                for (const auto& item : post->as_array()) {
                    if (!item.is_object()) look.fail("each 'post' entry must be an object");
                    // no scripts: post effects are screen shaders only
                    auto effect = parseEffect(Reader(item.as_object(), look.where() + " (post)"), {});
                    if (effect.kind != EffectSpec::Kind::Screen) look.fail("'post' entries must be \"screen\" effects");
                    result.post.push_back(std::move(effect));
                }
            }
            if (const auto* sky = look.find("sky")) {
                if (!sky->is_object()) look.fail("'sky' must be a \"shader\" effect");
                auto effect = parseEffect(Reader(sky->as_object(), look.where() + " (sky)"), {});
                if (effect.kind != EffectSpec::Kind::Shader) look.fail("'sky' must be a \"shader\" effect");
                result.sky = std::move(effect);
            }
        }
    }

    Look loadLook(const std::filesystem::path& path) {
        Look look;
        if (!std::filesystem::exists(path)) {
            engine::logging::warn("no {}; using the default look", path.string());
            return look;
        }
        try {
            const auto object = engine::utility::json::readObjectFile(path, "look");
            readLook(Reader(object, path.string()), look);
        } catch (const std::exception& error) {
            engine::logging::error("{}", error.what());
            return Look{};
        }
        return look;
    }
}
