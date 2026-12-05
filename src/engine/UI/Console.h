#ifndef METEORSHIP_CONSOLE_H
#define METEORSHIP_CONSOLE_H

// On-screen console, toggled with F12: shows the recent log lines (errors in red)
// and runs Lua typed into its input line, in the game's Lua state.

#include <array>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>

struct nk_context;

namespace sol {
    class state;
}

namespace ms::engine::ui {
    class Console {
        static inline bool openFlag = false;
        std::array<char, 256> input{};
        int inputLength = 0;
        bool focusInput = false;
        std::vector<std::string> history;
        std::size_t historyCursor = 0;
        // errors logged before the console was last open; newer ones show a red badge
        std::size_t seenErrors = 0;

        void drawErrorBadge(nk_context* ctx, sf::Vector2u windowSize) const;

        void run(sol::state& lua, std::string command);

    public:
        // true while the console is open; game input (steering, firing, Escape) ignores
        // the keyboard and mouse meanwhile
        static bool isOpen() { return openFlag; }
        void toggle();

        // call every frame between nk_input_end and rendering; when closed it only shows
        // a small red counter if new errors were logged
        void draw(nk_context* ctx, sf::Vector2u windowSize, sol::state& lua);
    };
}

#endif //METEORSHIP_CONSOLE_H
