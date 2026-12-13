#ifndef METEORSHIP_GRAPH_THEME_H
#define METEORSHIP_GRAPH_THEME_H

// The views' colours: the ones a view file, the stylesheet and Lua may name
// (textFill="warn", -fx-background-color: panel-fill, ui.color("cyan")), and the ones a node
// is drawn in when nothing gives it a colour. A game's look file gives its own (ui::Look,
// UI_SCREENS.md, The look); until one is read views get the plain one below.

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ui/Nuklear/nuklear_config.h"

namespace ms::ui::graph {
    struct Theme {
        // the names, matched whatever the case and with '-' and '_' alike; "none", "clear"
        // and "transparent" (no colour) are always there
        std::vector<std::pair<std::string, nk_color>> colors;

        nk_color text{230, 230, 230, 255};       // text
        nk_color textDim{160, 160, 160, 255};    // a tooltip's text
        nk_color halo{24, 24, 24, 255};          // around text with -ms-halo
        nk_color accent{90, 170, 255, 255};      // marks: a check, a slider's handle, a lit bar, the caret, a dragged item's frame
        nk_color accentMid{60, 120, 190, 255};   // a slider's filled part
        nk_color accentDeep{28, 48, 76, 255};    // the row of a combo box's list under the mouse
        nk_color border{110, 110, 110, 255};     // a check box's frame, a key cap, a scroll bar, a list's and a tooltip's frame
        nk_color panel{32, 32, 32, 255};         // behind a combo box's list and a tooltip
        nk_color field{20, 20, 20, 255};         // inside a check box, behind a dragged item
        nk_color off{60, 60, 60, 255};           // the unlit part of a bar or a slider
        nk_color empty{80, 80, 80, 255};         // a canvas's dashed lines
        nk_color ink{16, 16, 16, 255};           // text on an accent (the console's selection)
        nk_color rule{50, 50, 50, 255};          // thin lines between groups

        // the colour by that name, if it has one (not "none" and the like)
        [[nodiscard]] std::optional<nk_color> find(std::string_view name) const;
    };

    [[nodiscard]] const Theme& theme();
    // from now on: views read from then on name its colours, and every node is drawn in its
    // colours where nothing gives it one (a colour a view has already read stays)
    void setTheme(Theme theme);
}

#endif //METEORSHIP_GRAPH_THEME_H
