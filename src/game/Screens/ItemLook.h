#ifndef METEORSHIP_ITEMLOOK_H
#define METEORSHIP_ITEMLOOK_H

// How the game's things show on its screens: what kind a spell is and its kind's colours
// (the look file's "projectile" and "projectile-fill"...), and the number on a pilot's or a
// save file's folder.

#include <cstdint>
#include <string_view>

#include "ui/Nuklear/nuklear_config.h"

namespace ms::screens {
    // what a spell is, by its card's kind ("Projectile", "Modifier"...)
    enum class ItemKind { Projectile, Modifier, Multicast, Trigger, Utility, Turret };
    struct KindColors {
        nk_color line;
        nk_color fill;
    };
    [[nodiscard]] ItemKind kindOf(std::string_view cardKind);
    [[nodiscard]] const char* nameOf(ItemKind kind); // "PROJECTILE"
    // the look's colours for its slot: "projectile" and "projectile-fill"
    [[nodiscard]] KindColors colorsOf(ItemKind kind);

    // a file number from 1000 to 9999, the same every time for the same id (pilots, save files)
    [[nodiscard]] std::uint32_t fileNumber(std::string_view id);
}

#endif //METEORSHIP_ITEMLOOK_H
