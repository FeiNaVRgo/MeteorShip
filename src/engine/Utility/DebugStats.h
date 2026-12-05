#ifndef METEORSHIP_DEBUGSTATS_H
#define METEORSHIP_DEBUGSTATS_H

// Lines systems put up for the F1 overlay ("Tri pairs" -> "812 (GPU)"). A system
// reports on itself here, by label, instead of anyone holding on to it to ask.

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ms::engine::utility {
    class DebugStats {
    public:
        struct Line {
            std::string label;
            std::string value;
        };

    private:
        std::vector<Line> lines;

    public:
        // sets the line with this label, adding it the first time
        void set(const std::string_view label, std::string value) {
            const auto line = std::ranges::find(lines, label, &Line::label);
            if (line != lines.end()) {
                line->value = std::move(value);
            } else {
                lines.push_back({std::string(label), std::move(value)});
            }
        }

        void clear() { lines.clear(); }

        // in the order they were first set
        [[nodiscard]] const std::vector<Line>& getLines() const { return lines; }
    };
}

#endif //METEORSHIP_DEBUGSTATS_H
