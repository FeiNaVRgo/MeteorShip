#include "game/Screens/ItemLook.h"

#include <utility>

#include "ui/Graph/Theme.h"

namespace ms::screens {
    CardKind kindOf(const std::string_view cardKind) {
        if (cardKind == "Modifier") return CardKind::Modifier;
        if (cardKind == "Multicast") return CardKind::Multicast;
        if (cardKind == "Trigger") return CardKind::Trigger;
        if (cardKind == "Utility") return CardKind::Utility;
        if (cardKind == "Turret") return CardKind::Turret;
        return CardKind::Projectile; // projectiles, static ones, material and the rest all fire something
    }

    const char* nameOf(const CardKind kind) {
        switch (kind) {
            case CardKind::Projectile: return "PROJECTILE";
            case CardKind::Modifier: return "MODIFIER";
            case CardKind::Multicast: return "MULTICAST";
            case CardKind::Trigger: return "TRIGGER";
            case CardKind::Utility: return "UTILITY";
            case CardKind::Turret: break;
        }
        return "TURRET";
    }

    KindColors colorsOf(const CardKind kind) {
        // the look file's names for each kind's colours
        constexpr std::pair<std::string_view, std::string_view> Names[] = {
            {"projectile", "projectile-fill"}, {"modifier", "modifier-fill"}, {"multicast", "multicast-fill"},
            {"trigger", "trigger-fill"},       {"utility", "utility-fill"},   {"turret", "turret-fill"},
        };
        const auto& theme = ui::graph::theme();
        const auto& [line, fill] = Names[static_cast<std::size_t>(kind)];
        return {theme.find(line).value_or(theme.accentMid), theme.find(fill).value_or(theme.field)};
    }

    std::uint32_t fileNumber(const std::string_view id) {
        // FNV-1a
        std::uint32_t hash = 2166136261u;
        for (const char letter : id) hash = (hash ^ static_cast<unsigned char>(letter)) * 16777619u;
        return 1000u + hash % 9000u;
    }
}
