//
// Created by iformat on 10/19/26.
//

#include "Widget.h"

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <SFML/Graphics/Texture.hpp>

void ms::ui::WidgetDrawer::handleClick(
    const bool clicked, const std::function<void()>& onClick) const {
    if (!clicked || !onClick) return;
    if (input) {
        input->registerClick(onClick);
    } else {
        onClick();
    }
}

void ms::ui::WidgetDrawer::operator()(widgets::LabelWidget &w) const {
    if (w.visible) nk_label(ctx, w.text.c_str(), w.align);
}

void ms::ui::WidgetDrawer::operator()(widgets::ButtonWidget &w) const {
    if (w.style.has_value()) {
        nk_style_push_style_item(ctx, &ctx->style.button.normal, w.style.value().normal);
        nk_style_push_style_item(ctx, &ctx->style.button.hover, w.style.value().hover);
        nk_style_push_style_item(ctx, &ctx->style.button.active, w.style.value().active);
        // pushed, so the other buttons keep their border
        nk_style_push_float(ctx, &ctx->style.button.border, 0.f);
    }
    handleClick(nk_button_label(ctx, w.text.c_str()), w.onClick);
    if (w.style.has_value()) {
        nk_style_pop_float(ctx);
        nk_style_pop_style_item(ctx);
        nk_style_pop_style_item(ctx);
        nk_style_pop_style_item(ctx);
    }
}

void ms::ui::WidgetDrawer::operator()(widgets::InventorySlotWidget &w) const {
    if (!w.visible) return;
    const float previousBorder = ctx->style.button.border;
    nk_style_push_color(ctx, &ctx->style.button.border_color,
                        w.selected ? nk_rgb(255, 215, 0) : nk_rgb(90, 90, 90));
    ctx->style.button.border = 2.0f;
    const struct nk_rect bounds = nk_widget_bounds(ctx);

    bool clicked = false;
    if (w.icon) {
        const auto& texture = w.icon->getTexture();
        const auto textureSize = texture.getSize();
        const auto textureRect = w.icon->getTextureRect();
        const auto image = nk_subimage_handle(
            nk_handle_id(static_cast<int>(texture.getNativeHandle())),
            static_cast<nk_ushort>(textureSize.x),
            static_cast<nk_ushort>(textureSize.y),
            nk_rect(
                static_cast<float>(textureRect.position.x),
                static_cast<float>(textureRect.position.y),
                static_cast<float>(textureRect.size.x),
                static_cast<float>(textureRect.size.y)
            )
        );
        clicked = nk_button_image(ctx, image);
    } else {
        clicked = nk_button_label(ctx, w.itemName.empty() ? "+" : w.itemName.c_str());
    }
    ctx->style.button.border = previousBorder;
    nk_style_pop_color(ctx);

    // uses left, in the top-right corner; red once the spell is used up (L6)
    if (w.usesLeft >= 0 && ctx->style.font) {
        const std::string count = std::to_string(w.usesLeft);
        const auto* font = ctx->style.font;
        const float width = font->width(font->userdata, font->height, count.c_str(), static_cast<int>(count.size()));
        const auto box = nk_rect(bounds.x + bounds.w - width - 6.f, bounds.y + 3.f, width + 4.f, font->height + 2.f);
        auto* canvas = nk_window_get_canvas(ctx);
        nk_fill_rect(canvas, box, 2.f, nk_rgba(0, 0, 0, 170));
        nk_draw_text(canvas, nk_rect(box.x + 2.f, box.y + 1.f, width, font->height), count.c_str(),
                     static_cast<int>(count.size()), font, nk_rgba(0, 0, 0, 0),
                     w.usesLeft == 0 ? nk_rgb(235, 80, 80) : nk_rgb(255, 255, 255));
    }

    handleClick(clicked, w.onClick);
}

void ms::ui::WidgetDrawer::operator()(widgets::TurretStatusWidget &w) const {
    if (!w.visible) return;

    struct nk_rect bounds{};
    nk_widget(&bounds, ctx);

    const float manaRatio = w.manaMax > 0.f
        ? std::clamp(w.mana / w.manaMax, 0.f, 1.f)
        : 0.f;
    const float rechargeRatio = w.rechargeTime > 0.f
        ? std::clamp(w.rechargeRemaining / w.rechargeTime, 0.f, 1.f)
        : 0.f;
    auto* canvas = nk_window_get_canvas(ctx);
    const auto background = nk_rect(bounds.x, bounds.y, bounds.w, bounds.h);
    nk_fill_rect(canvas, background, 1.f, nk_rgb(35, 40, 48));

    const float manaHeight = bounds.h * manaRatio;
    nk_fill_rect(canvas,
                 nk_rect(bounds.x, bounds.y + bounds.h - manaHeight, bounds.w * 0.65f, manaHeight),
                 1.f, nk_rgb(45, 145, 235));

    const float rechargeHeight = bounds.h * rechargeRatio;
    nk_fill_rect(canvas,
                 nk_rect(bounds.x + bounds.w * 0.7f,
                         bounds.y + bounds.h - rechargeHeight,
                         bounds.w * 0.3f, rechargeHeight),
                 1.f, nk_rgb(235, 155, 45));

    if (nk_input_is_mouse_hovering_rect(&ctx->input, bounds)) {
        if (nk_tooltip_begin(ctx, 180.f)) {
            nk_layout_row_dynamic(ctx, 18.f, 1);
            nk_labelf(ctx, NK_TEXT_LEFT, "Mana: %.1f / %.1f",
                      static_cast<double>(w.mana), static_cast<double>(w.manaMax));
            nk_labelf(ctx, NK_TEXT_LEFT, "Recharge: %.1f s",
                      static_cast<double>(w.rechargeRemaining));
            nk_tooltip_end(ctx);
        }
    }
}

void ms::ui::WidgetDrawer::operator()(widgets::SliderWidget &w) const {
    if (nk_slider_float(ctx, w.min, &w.value, w.max, w.step) && w.onChanged) w.onChanged(w.value);
}

void ms::ui::WidgetDrawer::operator()(widgets::CheckboxWidget &w) const { nk_checkbox_label(ctx, w.text.c_str(), &w.checked); }

void ms::ui::WidgetDrawer::operator()(widgets::PropertyWidget &w) const { nk_property_int(ctx, w.name.c_str(), w.min, &w.value, w.max, w.step, 1.0f); }

void ms::ui::WidgetDrawer::operator()(widgets::DropdownWidget &w) const {
    if (w.options.empty()) return;

    std::vector<const char*> options;
    options.reserve(w.options.size());
    for (const auto& option : w.options) {
        options.push_back(option.c_str());
    }

    const int previousSelection = w.selected;
    w.selected = std::clamp(
        nk_combo(ctx, options.data(), static_cast<int>(options.size()), w.selected,
                 w.itemHeight, nk_vec2(360.f, 240.f)),
        0, static_cast<int>(options.size()) - 1);
    if (w.selected != previousSelection && w.onSelectionChanged) {
        w.onSelectionChanged(w.selected);
    }
}
