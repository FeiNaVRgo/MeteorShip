#ifndef METEORSHIP_ITEMLOOK_H
#define METEORSHIP_ITEMLOOK_H

// How the game's things show on its screens: what kind a spell is and its kind's colours
// (the look file's "projectile" and "projectile-fill"...), and the number on a pilot's or a
// save file's folder.

#include <cstdint>
#include <string_view>

#include "ui/Nuklear/nuklear_config.h"

namespace ms::screens {
    // what an item's card calls it (ItemInfo::kind: "Projectile", "Modifier"...), by the
    // colours it is shown in; whether it is a spell or a turret is inventory::ItemKind
    enum class CardKind { Projectile, Modifier, Multicast, Trigger, Utility, Turret };
    struct KindColors {
        nk_color line;
        nk_color fill;
    };
    [[nodiscard]] CardKind kindOf(std::string_view cardKind);
    [[nodiscard]] const char* nameOf(CardKind kind); // "PROJECTILE"
    // the look's colours for its slot: "projectile" and "projectile-fill"
    [[nodiscard]] KindColors colorsOf(CardKind kind);

    // a file number from 1000 to 9999, the same every time for the same id (pilots, save files)
    [[nodiscard]] std::uint32_t fileNumber(std::string_view id);
}

#endif //METEORSHIP_ITEMLOOK_H
