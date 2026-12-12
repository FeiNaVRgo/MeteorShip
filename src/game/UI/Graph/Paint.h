#ifndef METEORSHIP_GRAPH_PAINT_H
#define METEORSHIP_GRAPH_PAINT_H

// Drawing the scene graph onto a Nuklear canvas: every kind's look (its "skin"), from the
// properties the stylesheet gave it, so a view never draws anything itself. A Canvas node is
// drawn by its controller (Stage hands it a GraphicsContext).

#include <functional>

#include "game/UI/Graph/Node.h"
#include "game/UI/Graph/Toolkit.h"

namespace ms::ui::graph {
    class Painter {
        nk_command_buffer* canvas;
        const Toolkit& toolkit;
        float time = 0.f; // seconds the UI has run: a text field's caret blinks by it
        // a Canvas node's onDraw; the clip is already its box
        std::function<void(Node&)> drawCanvas;

        void box(const Node& node, struct nk_rect area, float opacity) const;
        void content(Node& node, float opacity);
        void text(const Node& node, struct nk_rect area, float opacity, float offsetY = 0.f) const;

    public:
        Painter(nk_command_buffer* canvas, const Toolkit& toolkit, std::function<void(Node&)> drawCanvas, float time = 0.f);
        // the node and everything in it, faded by `opacity`
        void paint(Node& node, float opacity = 1.f);
        // a ComboBox's open list, below it (Stage draws it over everything)
        void comboList(const Node& combo, int hovered) const;
        // a tooltip's words in a small box by the mouse (kept on screen)
        void tooltip(std::string_view words, float x, float y, float right, float bottom) const;
    };

    // where a ComboBox's open list is, and how tall each option is
    [[nodiscard]] struct nk_rect comboListArea(const Node& combo, const Toolkit& toolkit);
    [[nodiscard]] float comboItemHeight(const Node& combo, const Toolkit& toolkit);
    // the part of a node inside its padding
    [[nodiscard]] struct nk_rect contentArea(const Node& node);
    [[nodiscard]] struct nk_rect bounds(const Node& node);
    // where a Slider's value is for the mouse at x (snapped to its step)
    [[nodiscard]] double sliderValueAt(const Node& slider, float x);
}

#endif //METEORSHIP_GRAPH_PAINT_H
