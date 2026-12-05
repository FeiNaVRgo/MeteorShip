#include "engine/UI/UI.h"

#include <climits>

#include "engine/UI/Nk.h"
#include "engine/nuklear_config.h"

namespace ms::engine::ui {
    nk_style_button nineSliceButtonStyle(const sf::Texture& texture, const nk_ushort border) {
        const auto size = texture.getSize();
        const auto slice = nk_sub9slice_handle(
            nk_handle_id(static_cast<int>(texture.getNativeHandle())), static_cast<nk_ushort>(size.x),
            static_cast<nk_ushort>(size.y), nk_rect(0.f, 0.f, static_cast<float>(size.x), static_cast<float>(size.y)),
            border, border, border, border);
        nk_style_button style{};
        style.normal = style.hover = style.active = nk_style_item_nine_slice(slice);
        return style;
    }

    void UI::draw(nk_context* ctx, const sf::Vector2u windowSize) {
        StyleScope style(ctx);
        style.color(&ctx->style.window.background, nk_rgba(0, 0, 0, 0)).background(nk_rgba(0, 0, 0, 0));
        const struct nk_rect bounds{0.f, 0.f, static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)};
        nk_window_set_bounds(ctx, "GameUI", bounds);
        if (nk_begin(ctx, "GameUI", bounds, NK_WINDOW_NO_SCROLLBAR)) {
            const struct nk_rect content = nk_window_get_content_region(ctx);
            nk_layout_space_begin(ctx, NK_STATIC, content.h, INT_MAX);
            UIInputState input;
            if (root) root->render(ctx, {0.f, 0.f}, {bounds.w, bounds.h}, &input);
            nk_layout_space_end(ctx);
            input.dispatchClick();
        }
        nk_end(ctx);
    }
}
