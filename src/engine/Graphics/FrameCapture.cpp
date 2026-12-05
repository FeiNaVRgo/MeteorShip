#include "engine/Graphics/FrameCapture.h"

#include <chrono>
#include <format>
#include <system_error>
#include <utility>

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Texture.hpp>

#include "engine/Graphics/RenderPipeline.h"
#include "engine/Utility/Log.h"

namespace ms::engine::graphics {
    void captureFrame(sf::RenderWindow& window, RenderPipeline& pipeline, const std::filesystem::path& folder) {
        using View = RenderPipeline::DebugView;
        if (folder.empty()) {
            logging::warn("no screenshots folder, frame not captured");
            return;
        }
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto selected = pipeline.debugView();
        sf::Texture grab(window.getSize());
        constexpr std::pair<View, const char*> views[] = {
            {View::Scene, "scene"}, {View::Emissive, "emissive"}, {View::Bloom, "bloom"},
            {View::Light, "light"}, {View::Normals, "normals"}, {View::Final, "final"}};
        for (const auto& [view, name] : views) {
            while (pipeline.debugView() != view) pipeline.cycleDebugView();
            pipeline.present(window);
            grab.update(window);
            const auto file = folder / std::format("frame_{}_{}.png", stamp, name);
            if (!grab.copyToImage().saveToFile(file)) logging::error("could not save {}", file.string());
        }
        while (pipeline.debugView() != selected) pipeline.cycleDebugView();
        pipeline.present(window);
        logging::info("frame captured to {}", (folder / std::format("frame_{}_*.png", stamp)).string());
    }
}
