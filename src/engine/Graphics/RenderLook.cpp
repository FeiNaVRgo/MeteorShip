#include "engine/Graphics/RenderLook.h"

#include <algorithm>
#include <vector>

#include "engine/Files/Json.h"

namespace ms::engine::graphics {
    void readRenderLook(const files::json::Reader& look, RenderPipeline::Settings& settings) {
        auto& s = settings;
        s.backgroundColor = look.get("background_color", s.backgroundColor);
        s.ambientColor = look.get("ambient_color", s.ambientColor);
        s.scatter = look.nonNegative("scatter", s.scatter);
        s.backgroundLight = look.nonNegative("background_light", s.backgroundLight);
        s.emissiveStrength = look.nonNegative("glow_strength", s.emissiveStrength);
        s.lightHeight = look.positive("light_height", s.lightHeight);
        s.pixelSize = std::clamp(look.get("pixel_size", s.pixelSize), 1, 8);
        if (look.has("sun")) {
            const auto sun = look.child("sun");
            s.sunColor = sun.get("color", s.sunColor);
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
                const auto parts = files::json::as<std::vector<float>>(*tint, "grade.tint", grade.where());
                if (parts.size() != 3) grade.fail("'tint' must be [r, g, b] (1 = unchanged)");
                s.tint = {parts[0], parts[1], parts[2]};
            }
        }
    }
}
