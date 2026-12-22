#include "game/Inventory/ItemInfo.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <system_error>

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

    std::optional<std::string> textAt(const std::string_view text, const float strength) {
        std::string result;
        for (std::size_t at = 0; at < text.size();) {
            if (text[at] != '{') {
                result += text[at++];
                continue;
            }
            const auto end = text.find('}', at);
            if (end == std::string_view::npos) return std::nullopt;
            float number = 0.f;
            const auto* last = text.data() + end;
            const bool divided = text[at + 1] == '/';
            const auto* first = text.data() + at + (divided ? 2 : 1);
            if (const auto [read, error] = std::from_chars(first, last, number); error != std::errc{} || read != last) {
                return std::nullopt;
            }
            result += formatNumber(divided ? number / std::max(strength, 0.01f) : number * strength);
            at = end + 1;
        }
        return result;
    }
}
