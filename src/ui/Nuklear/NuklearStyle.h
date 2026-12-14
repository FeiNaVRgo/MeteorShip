#ifndef METEORSHIP_NUKLEARSTYLE_H
#define METEORSHIP_NUKLEARSTYLE_H

// Nuklear's own widgets (the console's edit field and scroll bars, its windows) in the
// theme's colours: no window draws a background of its own, edges are hard and square.

#include "ui/Graph/Theme.h"
#include "ui/Nuklear/nuklear_config.h"

namespace ms::ui::nuklear {
    void styleNuklear(nk_context* ctx, const graph::Theme& theme);
}

#endif //METEORSHIP_NUKLEARSTYLE_H
