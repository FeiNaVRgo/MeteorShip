#include "ui/Nuklear/NuklearStyle.h"

#include "ui/Draw.h"

namespace ms::ui::nuklear {
    void styleNuklear(nk_context* ctx, const graph::Theme& theme) {
        auto& style = ctx->style;
        const auto item = [](const nk_color color) { return nk_style_item_color(color); };

        style.text.color = theme.text;

        // windows draw nothing themselves: each view draws its own frames
        auto& win = style.window;
        win.fixed_background = item(draw::Clear);
        win.background = draw::Clear;
        win.border = 2.f;
        win.border_color = theme.border;
        win.popup_border = 2.f;
        win.popup_border_color = theme.border;
        win.combo_border = 2.f;
        win.combo_border_color = theme.border;
        win.group_border = 0.f;
        win.group_border_color = theme.rule;
        win.tooltip_border_color = theme.border;
        win.rounding = 0.f;
        win.padding = nk_vec2(16.f, 16.f);
        win.group_padding = nk_vec2(4.f, 4.f);
        win.popup_padding = nk_vec2(6.f, 6.f);
        win.combo_padding = nk_vec2(6.f, 6.f);
        win.tooltip_padding = nk_vec2(8.f, 6.f);
        win.spacing = nk_vec2(8.f, 8.f);
        win.scrollbar_size = nk_vec2(8.f, 8.f);

        auto& edit = style.edit;
        edit.normal = item(theme.field);
        edit.hover = item(theme.accentDeep);
        edit.active = item(theme.accentDeep);
        edit.border = 2.f;
        edit.border_color = theme.border;
        edit.rounding = 0.f;
        edit.cursor_normal = theme.accent;
        edit.cursor_hover = theme.accent;
        edit.cursor_text_normal = theme.ink;
        edit.cursor_text_hover = theme.ink;
        edit.text_normal = theme.text;
        edit.text_hover = theme.text;
        edit.text_active = theme.text;
        edit.selected_normal = theme.accentMid;
        edit.selected_hover = theme.accentMid;
        edit.selected_text_normal = theme.ink;
        edit.selected_text_hover = theme.ink;
        edit.padding = nk_vec2(8.f, 6.f);

        auto& slider = style.slider;
        slider.normal = item(draw::Clear);
        slider.hover = item(draw::Clear);
        slider.active = item(draw::Clear);
        slider.bar_normal = theme.off;
        slider.bar_hover = theme.off;
        slider.bar_active = theme.off;
        slider.bar_filled = theme.accentMid;
        slider.cursor_normal = item(theme.accent);
        slider.cursor_hover = item(draw::White);
        slider.cursor_active = item(theme.accentMid);
        slider.cursor_size = nk_vec2(10.f, 18.f);
        slider.bar_height = 4.f;
        slider.rounding = 0.f;

        for (auto* toggle : {&style.checkbox, &style.option}) {
            toggle->normal = item(theme.field);
            toggle->hover = item(theme.accentDeep);
            toggle->active = item(theme.accentDeep);
            toggle->cursor_normal = item(theme.accent);
            toggle->cursor_hover = item(theme.accent);
            toggle->border = 2.f;
            toggle->border_color = theme.border;
            toggle->text_normal = theme.text;
            toggle->text_hover = theme.text;
            toggle->text_active = theme.text;
        }

        auto& combo = style.combo;
        combo.normal = item(theme.field);
        combo.hover = item(theme.accentDeep);
        combo.active = item(theme.accentDeep);
        combo.border = 2.f;
        combo.border_color = theme.border;
        combo.rounding = 0.f;
        combo.label_normal = theme.text;
        combo.label_hover = theme.text;
        combo.label_active = theme.text;
        combo.symbol_normal = theme.accent;
        combo.symbol_hover = theme.accent;
        combo.symbol_active = theme.accent;
        combo.button.normal = item(theme.field);
        combo.button.hover = item(theme.accentDeep);
        combo.button.active = item(theme.accentDeep);
        combo.button.text_normal = theme.accent;
        combo.button.text_hover = theme.accent;
        combo.button.text_active = theme.accent;
        combo.button.border = 0.f;

        auto& choice = style.contextual_button;
        choice.normal = item(theme.panel);
        choice.hover = item(theme.accentDeep);
        choice.active = item(theme.accentDeep);
        choice.text_normal = theme.text;
        choice.text_hover = theme.accent;
        choice.text_active = theme.accent;
        choice.rounding = 0.f;

        for (auto* scroll : {&style.scrollv, &style.scrollh}) {
            scroll->normal = item(draw::Clear);
            scroll->hover = item(draw::Clear);
            scroll->active = item(draw::Clear);
            scroll->cursor_normal = item(theme.border);
            scroll->cursor_hover = item(theme.accentMid);
            scroll->cursor_active = item(theme.accent);
            scroll->border = 0.f;
            scroll->rounding = 0.f;
            scroll->rounding_cursor = 0.f;
            scroll->show_buttons = nk_false;
        }
    }
}
