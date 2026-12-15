#include "game/Content/Look.h"

#include <algorithm>

#include <exception>
#include <vector>

#include "engine/Files/Json.h"
#include "engine/Graphics/RenderLook.h"
#include "engine/Core/Log.h"

namespace ms::content {
    namespace {
        using engine::files::json::Reader;

        void readLook(const Reader& look, Look& result) {
            // the render pipeline's part: colours, the sun, grading, the pixel grid
            engine::graphics::readRenderLook(look, result.settings);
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
            engine::log::warn("no {}; using the default look", path.string());
            return look;
        }
        try {
            const auto object = engine::files::json::readObjectFile(path, "look");
            readLook(Reader(object, path.string()), look);
        } catch (const std::exception& error) {
            engine::log::error("{}", error.what());
            return Look{};
        }
        return look;
    }
}
