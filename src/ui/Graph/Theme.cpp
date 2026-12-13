#include "ui/Graph/Theme.h"

#include <cctype>
#include <utility>

namespace ms::ui::graph {
    namespace {
        // the same name, whatever the case, '-' and '_' alike
        bool sameName(const std::string_view a, const std::string_view b) {
            if (a.size() != b.size()) return false;
            for (std::size_t i = 0; i < a.size(); ++i) {
                const auto x = static_cast<char>(std::tolower(static_cast<unsigned char>(a[i] == '-' ? '_' : a[i])));
                const auto y = static_cast<char>(std::tolower(static_cast<unsigned char>(b[i] == '-' ? '_' : b[i])));
                if (x != y) return false;
            }
            return true;
        }

        Theme& current() {
            static Theme theme;
            return theme;
        }
    }

    std::optional<nk_color> Theme::find(const std::string_view name) const {
        // bindings read colours every frame: no strings made here
        for (const auto& [known, color] : colors) {
            if (sameName(name, known)) return color;
        }
        return std::nullopt;
    }

    const Theme& theme() { return current(); }

    void setTheme(Theme theme) { current() = std::move(theme); }
}
