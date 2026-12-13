#ifndef METEORSHIP_GRAPH_TOOLKIT_H
#define METEORSHIP_GRAPH_TOOLKIT_H

// What laying out and drawing the scene graph need from the UI around it: its fonts, the
// pictures a view shows, and the glass's dither. ui::Look (ui/Look.h) is the one there is.

#include <string>
#include <variant>

#include "ui/Graph/Node.h"
#include "ui/Draw.h"

namespace sf {
    class Sprite;
}

namespace ms::ui::graph {
    class Toolkit {
    public:
        virtual ~Toolkit() = default;
        [[nodiscard]] virtual const draw::Font& font(FontId id) const = 0;
        // an ImageView's picture: a number the game put in a model this frame, or a sprite's
        // name; nullptr when there is none
        [[nodiscard]] virtual const sf::Sprite* picture(const std::variant<int, std::string>& image) const = 0;
        [[nodiscard]] virtual struct nk_image dither() const = 0;
    };
}

#endif //METEORSHIP_GRAPH_TOOLKIT_H
