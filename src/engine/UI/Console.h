#ifndef METEORSHIP_CONSOLE_H
#define METEORSHIP_CONSOLE_H

// On-screen console, toggled with F12: shows the recent log lines (errors in red)
// and runs Lua typed into its input line, in the game's Lua state.

#include <array>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "engine/nuklear_config.h"

namespace sol {
    class state;
}

namespace ms::engine::ui {
    // how the console looks; the game's UI fills it from its theme
    struct ConsoleStyle {
        const nk_user_font* font = nullptr; // nullptr: Nuklear's current font
        nk_color background = nk_rgba(8, 10, 14, 230);
        nk_color border = nk_rgb(60, 66, 80);
        nk_color text = nk_rgb(200, 205, 215);
        nk_color warning = nk_rgb(240, 200, 90);
        nk_color error = nk_rgb(255, 110, 100);
        nk_color badgeBackground = nk_rgba(120, 20, 20, 200);
        nk_color badgeText = nk_rgb(255, 230, 230);
    };

    class Console {
        static inline bool openFlag = false;
        std::array<char, 256> input{};
        int inputLength = 0;
        bool focusInput = false;
        std::vector<std::string> history;
        std::size_t historyCursor = 0;
        // errors logged before the console was last open; newer ones show a red badge
        std::size_t seenErrors = 0;

        void drawErrorBadge(nk_context* ctx, sf::Vector2u windowSize, const ConsoleStyle& style) const;

        void run(sol::state& lua, std::string command);

    public:
        // true while the console is open; game input (steering, firing, Escape) ignores
        // the keyboard and mouse meanwhile
        static bool isOpen() { return openFlag; }
        void toggle();

        // call every frame between nk_input_end and rendering; when closed it only shows
        // a small red counter if new errors were logged
        void draw(nk_context* ctx, sf::Vector2u windowSize, sol::state& lua, const ConsoleStyle& style = {});
    };
}

#endif //METEORSHIP_CONSOLE_H
