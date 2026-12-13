#ifndef METEORSHIP_TESTS_UILOOK_H
#define METEORSHIP_TESTS_UILOOK_H

// The game's colours by name, from its look file, as the game's ui::Look sets them when it
// starts. A UI test that reads colours calls this first; the look file is read once.

#include "ui/Graph/Theme.h"
#include "ui/Look.h"

namespace ms::test {
    inline void useGameLook() {
        static const bool read = [] {
            ui::graph::setTheme(ui::readLook().theme);
            return true;
        }();
        (void)read;
    }
}

#endif //METEORSHIP_TESTS_UILOOK_H
