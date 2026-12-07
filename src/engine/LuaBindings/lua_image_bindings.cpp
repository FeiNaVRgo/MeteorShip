#include "engine/LuaBindings/lua_image_bindings.h"

#include "engine/LuaBindings/sol_optional_compat.h"

#include <stdexcept>
#include <string>

#include <SFML/Graphics/Image.hpp>

namespace ms::engine::scripting {
    namespace {
        constexpr int MaxSide = 4096;

        // sf.Image(width, height): every pixel transparent
        sf::Image makeImage(const int width, const int height) {
            if (width < 1 || height < 1 || width > MaxSide || height > MaxSide) {
                throw std::runtime_error("sf.Image(" + std::to_string(width) + ", " + std::to_string(height) +
                                         "): each side must be 1 to " + std::to_string(MaxSide));
            }
            return sf::Image({static_cast<unsigned>(width), static_cast<unsigned>(height)}, sf::Color::Transparent);
        }

        bool inside(const sf::Image& image, const int x, const int y) {
            const auto size = image.getSize();
            return x >= 0 && y >= 0 && static_cast<unsigned>(x) < size.x && static_cast<unsigned>(y) < size.y;
        }
    }

    void lua_image_bind(sol::state& lua) {
        // Pixels outside the image read as transparent and writes to them are left out,
        // so drawing code doesn't have to clip.
        lua.new_usertype<sf::Image>("Image",
            sol::call_constructor, sol::factories(&makeImage),
            "new", sol::factories(&makeImage),
            "width", sol::property([](const sf::Image& image) { return image.getSize().x; }),
            "height", sol::property([](const sf::Image& image) { return image.getSize().y; }),
            "get_pixel", [](const sf::Image& image, const int x, const int y) {
                if (!inside(image, x, y)) return sf::Color::Transparent;
                return image.getPixel({static_cast<unsigned>(x), static_cast<unsigned>(y)});
            },
            "set_pixel", [](sf::Image& image, const int x, const int y, const sf::Color& color) {
                if (inside(image, x, y)) image.setPixel({static_cast<unsigned>(x), static_cast<unsigned>(y)}, color);
            });
        lua["sf"]["Image"] = lua["Image"];
    }
}
