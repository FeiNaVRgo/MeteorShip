#ifndef METEORSHIP_FRAMECAPTURE_H
#define METEORSHIP_FRAMECAPTURE_H

#include <filesystem>

namespace sf {
    class RenderWindow;
}

namespace ms::engine::graphics {
    class RenderPipeline;

    // Presents the frame once per render view (scene, glow buffer, bloom, light buffer,
    // normals, final) and saves each as <folder>/frame_<time>_<view>.png, for tuning.
    // The window is left showing the view that was selected before.
    void captureFrame(sf::RenderWindow& window, RenderPipeline& pipeline, const std::filesystem::path& folder);
}

#endif //METEORSHIP_FRAMECAPTURE_H
