//
// Created by iformat on 10/19/26.
//

#include "engine/UI/Widget.h"
#include "engine/UI/Nk.h"

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <SFML/Graphics/Texture.hpp>

void ms::engine::ui::WidgetDrawer::handleClick(
    const bool clicked, const std::function<void()>& onClick) const {
    if (!clicked || !onClick) return;
    if (input) {
        input->registerClick(onClick);
    } else {
        onClick();
    }
}

void ms::engine::ui::WidgetDrawer::operator()(widgets::LabelWidget &w) const {
    if (w.visible) nk_label(ctx, w.text.c_str(), w.align);
}

void ms::engine::ui::WidgetDrawer::operator()(widgets::ButtonWidget &w) const {
    handleClick(button(ctx, w.text.c_str(), w.style ? &*w.style : nullptr), w.onClick);
}

namespace {
    using Highlight = ms::engine::ui::widgets::InventorySlotWidget::Highlight;

    nk_color borderColor(const Highlight highlight) {
        switch (highlight) {
            case Highlight::Hovered: return nk_rgb(200, 205, 215);
            case Highlight::Dragged: return nk_rgb(255, 215, 0);
            case Highlight::DropAllowed: return nk_rgb(90, 220, 110);
            case Highlight::DropRefused: return nk_rgb(225, 70, 70);
            case Highlight::None: break;
        }
        return nk_rgb(90, 90, 90);
    }

    struct nk_rect inset(const struct nk_rect rect, const float by) {
        return nk_rect(rect.x + by, rect.y + by, rect.w - 2.f * by, rect.h - 2.f * by);
    }
}

void ms::engine::ui::WidgetDrawer::operator()(widgets::InventorySlotWidget &w) const {
    if (!w.visible) return;
    struct nk_rect bounds{};
    nk_widget(&bounds, ctx);
    auto* canvas = nk_window_get_canvas(ctx);

    const bool target = w.highlight == Highlight::DropAllowed || w.highlight == Highlight::DropRefused;
    nk_fill_rect(canvas, bounds, 3.f, target ? nk_rgba(40, 48, 60, 235) : nk_rgba(22, 26, 34, 215));
    nk_stroke_rect(canvas, bounds, 3.f, 2.f, borderColor(w.highlight));

    // the item; faded while it is being dragged (the copy under the mouse is the real one)
    const nk_color tint = w.highlight == Highlight::Dragged ? nk_rgba(255, 255, 255, 70) : nk_rgb(255, 255, 255);
    const auto* font = ctx->style.font;
    if (w.icon) {
        const auto image = subImage(*w.icon);
        nk_draw_image(canvas, inset(bounds, 4.f), &image, tint);
    } else if (!w.itemName.empty() && font) {
        nk_draw_text(canvas, inset(bounds, 3.f), w.itemName.c_str(), static_cast<int>(w.itemName.size()), font,
                     nk_rgba(0, 0, 0, 0), tint);
    }

    // uses left, in the top-right corner; red once the spell is used up (L6)
    if (w.usesLeft >= 0 && font) {
        const std::string count = std::to_string(w.usesLeft);
        const float width = font->width(font->userdata, font->height, count.c_str(), static_cast<int>(count.size()));
        const auto box = nk_rect(bounds.x + bounds.w - width - 6.f, bounds.y + 3.f, width + 4.f, font->height + 2.f);
        nk_fill_rect(canvas, box, 2.f, nk_rgba(0, 0, 0, 170));
        nk_draw_text(canvas, nk_rect(box.x + 2.f, box.y + 1.f, width, font->height), count.c_str(),
                     static_cast<int>(count.size()), font, nk_rgba(0, 0, 0, 0),
                     w.usesLeft == 0 ? nk_rgb(235, 80, 80) : nk_rgb(255, 255, 255));
    }
}

void ms::engine::ui::WidgetDrawer::operator()(widgets::TurretStatusWidget &w) const {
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
    // the numbers are on the turret's card, shown while the mouse is over the bars
}

void ms::engine::ui::WidgetDrawer::operator()(widgets::SliderWidget &w) const {
    if (nk_slider_float(ctx, w.min, &w.value, w.max, w.step) && w.onChanged) w.onChanged(w.value);
}

void ms::engine::ui::WidgetDrawer::operator()(widgets::CheckboxWidget &w) const {
    if (nk_checkbox_label(ctx, w.text.c_str(), &w.checked) && w.onChanged) w.onChanged(w.checked != 0);
}

void ms::engine::ui::WidgetDrawer::operator()(widgets::PropertyWidget &w) const { nk_property_int(ctx, w.name.c_str(), w.min, &w.value, w.max, w.step, 1.0f); }

void ms::engine::ui::WidgetDrawer::operator()(widgets::DropdownWidget &w) const {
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
