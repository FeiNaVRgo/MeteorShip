#include "game/Screens/ItemLook.h"

#include <string>

#include "ui/Graph/Theme.h"

namespace ms::screens {
    ItemColors colorsOf(const std::string_view look) {
        const auto& theme = ui::graph::theme();
        return {theme.find(look).value_or(theme.accentMid), theme.find(std::string(look) + "-fill").value_or(theme.field)};
    }

    std::uint32_t fileNumber(const std::string_view id) {
        // FNV-1a
        std::uint32_t hash = 2166136261u;
        for (const char letter : id) hash = (hash ^ static_cast<unsigned char>(letter)) * 16777619u;
        return 1000u + hash % 9000u;
    }
}
