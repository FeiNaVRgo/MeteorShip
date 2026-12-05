#ifndef METEORSHIP_FPSOVERLAY_H
#define METEORSHIP_FPSOVERLAY_H

// The frame rate in the bottom-right corner, averaged over half a second.

#include <string>

#include <SFML/System/Time.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/UI/Nk.h"

namespace ms::engine::ui {
    class FpsOverlay {
        static constexpr float SampleSeconds = 0.5f;

        float sampleTime = 0.f;
        unsigned sampleFrames = 0;
        std::string label = "FPS: --";

        struct BottomRight {
            sf::Vector2f margin{8.f, 8.f};
            struct nk_rect operator()(const sf::Vector2f window, const sf::Vector2f size) const {
                return nk_rect(window.x - size.x - margin.x, window.y - size.y - margin.y, size.x, size.y);
            }
        };

    public:
        void addFrame(const sf::Time elapsed) {
            sampleTime += elapsed.asSeconds();
            ++sampleFrames;
            if (sampleTime < SampleSeconds) return;
            label = "FPS: " + std::to_string(static_cast<unsigned>(static_cast<float>(sampleFrames) / sampleTime));
            sampleTime = 0.f;
            sampleFrames = 0;
        }

        void draw(nk_context* ctx, const sf::Vector2u window) const {
            const Panel<BottomRight> panel{.name = "FPS", .size = {92.f, 26.f}, .style = PanelStyle::overlay(0)};
            panel.draw(ctx, window, [&] {
                nk_layout_row_dynamic(ctx, 22.f, 1);
                nk_label(ctx, label.c_str(), NK_TEXT_ALIGN_RIGHT | NK_TEXT_ALIGN_MIDDLE);
            });
        }
    };
}

#endif //METEORSHIP_FPSOVERLAY_H
