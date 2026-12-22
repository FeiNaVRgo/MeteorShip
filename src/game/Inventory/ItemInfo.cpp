#include "game/Inventory/ItemInfo.h"

#include <cmath>
#include <format>

namespace ms::inventory {
    const std::string* ItemInfo::stat(const std::string& label) const {
        for (const auto& line : stats) {
            if (line.label == label) return &line.value;
        }
        return nullptr;
    }

    std::string formatNumber(const float value) {
        // two decimals at most, without trailing zeros
        const float rounded = std::round(value * 100.f) / 100.f;
        std::string text = std::format("{:.2f}", rounded == 0.f ? 0.f : rounded);
        while (text.back() == '0') text.pop_back();
        if (text.back() == '.') text.pop_back();
        return text;
    }

    std::string formatSigned(const float value) {
        const auto text = formatNumber(value);
        return text != "0" && text.front() != '-' ? "+" + text : text;
    }
}
