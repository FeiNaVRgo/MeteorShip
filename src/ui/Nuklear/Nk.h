#ifndef METEORSHIP_NK_H
#define METEORSHIP_NK_H

// Small building blocks over Nuklear, so code says what it shows and not how Nuklear
// wants its style stack and windows handled (the views don't need them; the console uses
// them directly).
//
//   Panel<place::Center, focus::Always> box{.name = "Box", .size = {260.f, 220.f}};
//   box.draw(ctx, windowSize, [&] { nk_layout_row_dynamic(ctx, 18.f, 1); nk_label(ctx, "Hi", NK_TEXT_LEFT); });
//
// Where a panel sits (Placement) and when it is pulled to the front (Focus) are
// strategies picked by template argument; any type with the same call shape works.

#include <concepts>
#include <utility>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>

#include "ui/Nuklear/nuklear_config.h"

namespace ms::ui::nuklear {
    // Pushes onto Nuklear's style stacks and pops all of it again when it goes out of scope.
    class StyleScope {
        nk_context* ctx;
        int items = 0;
        int colors = 0;
        int floats = 0;
        int fonts = 0;

    public:
        explicit StyleScope(nk_context* ctx) : ctx(ctx) {}
        StyleScope(const StyleScope&) = delete;
        StyleScope& operator=(const StyleScope&) = delete;
        ~StyleScope() {
            while (fonts-- > 0) nk_style_pop_font(ctx);
            while (floats-- > 0) nk_style_pop_float(ctx);
            while (colors-- > 0) nk_style_pop_color(ctx);
            while (items-- > 0) nk_style_pop_style_item(ctx);
        }

        StyleScope& item(nk_style_item* target, const nk_style_item value) {
            if (nk_style_push_style_item(ctx, target, value)) ++items;
            return *this;
        }
        StyleScope& color(nk_color* target, const nk_color value) {
            if (nk_style_push_color(ctx, target, value)) ++colors;
            return *this;
        }
        StyleScope& real(float* target, const float value) {
            if (nk_style_push_float(ctx, target, value)) ++floats;
            return *this;
        }
        StyleScope& font(const nk_user_font* value) {
            if (nk_style_push_font(ctx, value)) ++fonts;
            return *this;
        }
        StyleScope& background(const nk_color value) {
            return item(&ctx->style.window.fixed_background, nk_style_item_color(value));
        }
    };

    // the part `rect` of an SFML texture as a Nuklear image
    inline struct nk_image subImage(const sf::Texture& texture, const sf::IntRect rect) {
        const auto size = texture.getSize();
        return nk_subimage_handle(nk_handle_id(static_cast<int>(texture.getNativeHandle())),
                                  static_cast<nk_ushort>(size.x), static_cast<nk_ushort>(size.y),
                                  nk_rect(static_cast<float>(rect.position.x), static_cast<float>(rect.position.y),
                                          static_cast<float>(rect.size.x), static_cast<float>(rect.size.y)));
    }

    inline struct nk_image subImage(const sf::Sprite& sprite) {
        return subImage(sprite.getTexture(), sprite.getTextureRect());
    }

    // ---- placement strategies: where a panel of a given size goes in the window ----

    template<typename P>
    concept Placement = requires(const P placement, sf::Vector2f window, sf::Vector2f size) {
        { placement(window, size) } -> std::convertible_to<struct nk_rect>;
    };

    namespace place {
        struct Center {
            sf::Vector2f offset{};
            struct nk_rect operator()(const sf::Vector2f window, const sf::Vector2f size) const {
                return nk_rect((window.x - size.x) / 2.f + offset.x, (window.y - size.y) / 2.f + offset.y,
                               size.x, size.y);
            }
        };

        struct TopCenter {
            float gap = 0.f;
            struct nk_rect operator()(const sf::Vector2f window, const sf::Vector2f size) const {
                return nk_rect((window.x - size.x) / 2.f, gap, size.x, size.y);
            }
        };

        struct BottomCenter {
            float gap = 0.f;
            struct nk_rect operator()(const sf::Vector2f window, const sf::Vector2f size) const {
                return nk_rect((window.x - size.x) / 2.f, window.y - size.y - gap, size.x, size.y);
            }
        };

        // against the right edge, centred vertically
        struct RightCenter {
            float margin = 0.f;
            struct nk_rect operator()(const sf::Vector2f window, const sf::Vector2f size) const {
                return nk_rect(window.x - size.x - margin, (window.y - size.y) / 2.f, size.x, size.y);
            }
        };

        // a fixed spot from the top-left corner
        struct At {
            sf::Vector2f position{};
            struct nk_rect operator()(sf::Vector2f, const sf::Vector2f size) const {
                return nk_rect(position.x, position.y, size.x, size.y);
            }
        };
    }

    // ---- focus strategies: when a panel is brought in front of other windows ----
    // (the inventory window covers the whole screen, so panels with buttons need this)

    template<typename F>
    concept FocusPolicy = requires(const F focus, nk_context* ctx, const char* name, struct nk_rect bounds) {
        focus(ctx, name, bounds);
    };

    namespace focus {
        struct Never {
            void operator()(nk_context*, const char*, struct nk_rect) const {}
        };
        struct Always {
            void operator()(nk_context* ctx, const char* name, struct nk_rect) const { nk_window_set_focus(ctx, name); }
        };
        struct OnHover {
            void operator()(nk_context* ctx, const char* name, const struct nk_rect bounds) const {
                if (nk_input_is_mouse_hovering_rect(&ctx->input, bounds)) nk_window_set_focus(ctx, name);
            }
        };
    }

    // background and window flags
    struct PanelStyle {
        nk_color background = nk_rgba(0, 0, 0, 110);
        nk_flags flags = NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR;

        // see-through, no input: read-only information
        static PanelStyle overlay(const int alpha = 110) {
            return {nk_rgba(0, 0, 0, alpha), NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR};
        }
        // dark and bordered, takes clicks: menus and shops
        static PanelStyle dialog() {
            return {nk_rgba(12, 16, 24, 225), NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR};
        }
    };

    // A Nuklear window placed by P, brought forward by F.
    template<Placement P, FocusPolicy F = focus::Never>
    struct Panel {
        const char* name;
        sf::Vector2f size;
        P placement{};
        PanelStyle style{};
        F focus{};

        [[nodiscard]] struct nk_rect bounds(const sf::Vector2u window) const {
            return placement(sf::Vector2f(window), size);
        }

        // draws body() inside the window and returns where the window went
        template<std::invocable Body>
        struct nk_rect draw(nk_context* ctx, const sf::Vector2u window, Body&& body) const {
            const struct nk_rect area = bounds(window);
            {
                StyleScope scope(ctx);
                scope.background(style.background);
                nk_window_set_bounds(ctx, name, area);
                if (nk_begin(ctx, name, area, style.flags)) std::forward<Body>(body)();
                nk_end(ctx);
            }
            focus(ctx, name, area);
            return area;
        }
    };
}

#endif //METEORSHIP_NK_H
