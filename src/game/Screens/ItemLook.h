#ifndef METEORSHIP_ITEMLOOK_H
#define METEORSHIP_ITEMLOOK_H

// How the game's things show on its screens: an item's colours (the look file's "projectile" and
// "projectile-fill"...), the case of its words, and the number on a pilot's or a save file's
// folder.

#include <cstdint>
#include <string>
#include <string_view>

#include "ui/Nuklear/nuklear_config.h"

namespace ms::screens {
    struct ItemColors {
        nk_color line;
        nk_color fill;
    };
    // the look file's colours for an item that looks like that (inventory::ItemInfo::look):
    // "projectile", and "projectile-fill" behind it; a plain slot's for a look it hasn't
    [[nodiscard]] ItemColors colorsOf(std::string_view look);

    // "slot" -> "SLOT", and "slot" -> "Slot"
    [[nodiscard]] std::string upper(std::string_view text);
    [[nodiscard]] std::string capitalized(std::string_view text);

    // a file number from 1000 to 9999, the same every time for the same id (pilots, save files)
    [[nodiscard]] std::uint32_t fileNumber(std::string_view id);
}

#endif //METEORSHIP_ITEMLOOK_H
